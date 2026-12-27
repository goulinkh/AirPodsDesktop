//
// AirPodsDesktop - AirPods Desktop User Experience Enhancement Program.
// Copyright (C) 2021-2022 SpriteOvO
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//

#include "LowAudioLatency.h"

#include <cstring>

#include "../Logger.h"

namespace Core::LowAudioLatency {

namespace Details {

void SilenceSource::SetSampleFormat(QAudioFormat::SampleFormat format)
{
    _fillByte = format == QAudioFormat::UInt8 ? static_cast<char>(0x80) : 0;
}

qint64 SilenceSource::bytesAvailable() const
{
    // Silence never runs out; let the sink pull as much as it wants.
    return QIODevice::bytesAvailable() + (1 << 20);
}

qint64 SilenceSource::readData(char *data, qint64 maxSize)
{
    if (maxSize <= 0) {
        return 0;
    }
    std::memset(data, _fillByte, static_cast<size_t>(maxSize));
    return maxSize;
}

} // namespace Details

Controller::Controller(QObject *parent) : QObject{parent}
{
    connect(this, &Controller::ControlSafely, this, &Controller::Control);
    connect(this, &Controller::SetDeviceConnectedSafely, this, &Controller::SetDeviceConnected);
    connect(
        &_mediaDevices, &QMediaDevices::audioOutputsChanged, this,
        &Controller::OnAudioOutputsChanged);

    _initTimer.setInterval(kRetryInterval);
    _initTimer.callOnTimeout([this] {
        if (!_enabled || !_deviceConnected) {
            _initTimer.stop();
            return;
        }
        StartWhenReady();
    });
}

Controller::~Controller()
{
    _initTimer.stop();
    ResetAudio();
}

bool Controller::Initialize()
{
    // issue #20
    //
    // Opening a stream when no audio output device is enabled keeps failing until the device list
    // changes, so wait for a device instead.
    _audioDevice = QMediaDevices::defaultAudioOutput();
    if (_audioDevice.isNull()) {
        LOG(Warn, "LowAudioLatency: Try to init, but no audio output device is enabled.");
        return false;
    }

    const auto format = _audioDevice.preferredFormat();
    _silence.SetSampleFormat(format.sampleFormat());

    _audioSink = std::make_unique<QAudioSink>(_audioDevice, format);
    _audioSink->setBufferSize(format.bytesForDuration(
        std::chrono::duration_cast<std::chrono::microseconds>(kBufferDuration).count()));
    connect(_audioSink.get(), &QAudioSink::stateChanged, this, &Controller::OnSinkStateChanged);

    _inited = true;
    LOG(Info, "LowAudioLatency: Silent stream prepared on '{}' ({} Hz, {} channels).",
        _audioDevice.description().toStdString(), format.sampleRate(), format.channelCount());
    return true;
}

bool Controller::StartWhenReady()
{
    if (!_inited && !Initialize()) {
        if (!_initTimer.isActive()) {
            _initTimer.start();
        }
        return false;
    }

    _initTimer.stop();
    Start();
    return true;
}

void Controller::ResetAudio()
{
    if (_audioSink) {
        // Stopping on purpose is not a failure; do not let it reach `OnSinkStateChanged`.
        _audioSink->disconnect(this);
    }
    Stop();
    _audioSink.reset();
    _audioDevice = {};
    _inited = false;
}

void Controller::Control(bool enable)
{
    LOG(Info, "LowAudioLatency::Controller Control: {}, _inited: {}", enable, _inited);

    _enabled = enable;

    if (enable) {
        if (!_deviceConnected) {
            LOG(Info, "LowAudioLatency: Waiting for the bound device to connect.");
            return;
        }
        StartWhenReady();
    }
    else {
        _initTimer.stop();
        ResetAudio();
    }
}

void Controller::SetDeviceConnected(bool connected)
{
    if (_deviceConnected == connected) {
        return;
    }

    _deviceConnected = connected;
    if (!_enabled) {
        return;
    }

    if (!connected) {
        LOG(Info, "LowAudioLatency: Bound device disconnected; releasing the audio stream.");
        _initTimer.stop();
        ResetAudio();
        return;
    }

    LOG(Info, "LowAudioLatency: Bound device connected; starting the silent stream.");
    StartWhenReady();
}

void Controller::OnAudioOutputsChanged()
{
    if (!_enabled || !_deviceConnected) {
        return;
    }

    if (!_inited) {
        // An output may have just become available; no need to wait for the retry timer.
        StartWhenReady();
        return;
    }

    // The stream is bound to the device it was opened on. Follow the default output, so the
    // stream keeps the device in use awake rather than one that is gone or no longer used.
    if (QMediaDevices::defaultAudioOutput().id() == _audioDevice.id()) {
        return;
    }

    LOG(Info, "LowAudioLatency: Default audio output changed; reopening the silent stream.");
    ResetAudio();
    StartWhenReady();
}

void Controller::OnSinkStateChanged(QAudio::State state)
{
    if (state != QAudio::StoppedState || !_audioSink || !_enabled) {
        return;
    }

    const auto error = _audioSink->error();
    if (error == QAudio::NoError) {
        return;
    }

    LOG(Warn, "LowAudioLatency: Silent stream stopped with error {}. Reinit later.",
        static_cast<int>(error));

    // Do not destroy the sink while it is emitting its state signal.
    const auto *failedSink = _audioSink.get();
    QTimer::singleShot(0, this, [this, failedSink] {
        if (!_enabled || !_deviceConnected || _audioSink.get() != failedSink) {
            return;
        }
        ResetAudio();
        _initTimer.start();
    });
}

void Controller::Start()
{
    if (!_inited || !_enabled || !_deviceConnected || !_audioSink) {
        return;
    }

    if (_audioSink->state() == QAudio::StoppedState) {
        if (!_silence.isOpen()) {
            // Unbuffered, so silence prefetched for a previous device's sample format is never
            // handed to the next one.
            _silence.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        }
        _audioSink->start(&_silence);
    }
}

void Controller::Stop()
{
    if (_audioSink) {
        _audioSink->stop();
    }
}

} // namespace Core::LowAudioLatency
