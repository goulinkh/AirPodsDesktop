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

#pragma once

#include <chrono>
#include <memory>

#include <QAudioDevice>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QTimer>

using namespace std::chrono_literals;

namespace Core::LowAudioLatency {

namespace Details {

// An endless source of silent samples for a pull-mode `QAudioSink`.
class SilenceSource : public QIODevice
{
    Q_OBJECT

public:
    using QIODevice::QIODevice;

    // Unsigned 8-bit samples are silent at 0x80; every other format is silent at zero.
    void SetSampleFormat(QAudioFormat::SampleFormat format);

    bool isSequential() const override
    {
        return true;
    }
    qint64 bytesAvailable() const override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override
    {
        return -1;
    }

private:
    char _fillByte{0};
};

} // namespace Details

// Keeps an output stream of silence open while the bound device is connected, so the audio path
// stays awake and the first sound is not delayed or clipped.
//
// The stream writes silent samples straight to the audio device. It used to loop a silent MP3
// through `QMediaPlayer`, whose FFmpeg playback thread could start spinning a full CPU core after
// hours of looping.
class Controller : public QObject
{
    Q_OBJECT

public:
    Controller(QObject *parent = nullptr);
    ~Controller();

Q_SIGNALS:
    void ControlSafely(bool enable);
    void SetDeviceConnectedSafely(bool connected);

private:
    constexpr static inline auto kRetryInterval = 30s;
    // Roughly how much silence the sink buffers. A larger buffer means fewer wakeups.
    constexpr static inline auto kBufferDuration = 200ms;

    QMediaDevices _mediaDevices;
    Details::SilenceSource _silence;
    std::unique_ptr<QAudioSink> _audioSink;
    QAudioDevice _audioDevice;
    QTimer _initTimer;
    bool _inited{false}, _enabled{false}, _deviceConnected{false};

    bool Initialize();
    bool StartWhenReady();
    void ResetAudio();
    void Control(bool enable);
    void SetDeviceConnected(bool connected);
    void OnAudioOutputsChanged();
    void OnSinkStateChanged(QAudio::State state);

    void Start();
    void Stop();
};

} // namespace Core::LowAudioLatency
