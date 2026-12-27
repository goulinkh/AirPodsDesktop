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

#include "TrayIcon.h"
#include "Theme.h"
#include "Utils.h"
#include "HeadsetGlyph.h"

#include <QFont>
#include <QApplication>
#include <QPainter>
#include <QPainterPath>

#include <Config.h>
namespace Gui {

TrayIcon::TrayIcon(
    std::function<int()> getCurrentLocaleIndex, Core::QuickConnect::Controller &quickConnect)
    : _quickConnect{quickConnect}, _settingsWindow{std::move(getCurrentLocaleIndex), quickConnect}
{
    Theme::ConfigurePopupSurface(_menu);

    connect(_actionNewVersion, &QAction::triggered, this, &TrayIcon::OnNewVersionClicked);
    connect(_actionLowAudioLatency, &QAction::triggered, this, [](bool enabled) {
        Core::Settings::ModifiableAccess()->low_audio_latency = enabled;
    });
    connect(_actionSettings, &QAction::triggered, this, &TrayIcon::OnSettingsClicked);
    connect(_actionAbout, &QAction::triggered, this, &TrayIcon::OnAboutClicked);
    connect(_actionQuit, &QAction::triggered, this, [] { Utils::Qt::QuitApplicationSafely(); });
    connect(_tray, &QSystemTrayIcon::activated, this, &TrayIcon::OnIconClicked);
    connect(
        &_quickConnect, &Core::QuickConnect::Controller::OutcomeChanged, this,
        &TrayIcon::OnQuickConnectOutcome);

    connect(
        this, &TrayIcon::OnTrayIconBatteryChangedSafely, this, &TrayIcon::OnTrayIconBatteryChanged);
    connect(
        this, &TrayIcon::OnLowAudioLatencyChangedSafely, this, &TrayIcon::OnLowAudioLatencyChanged);

    _actionNewVersion->setVisible(false);
    _actionLowAudioLatency->setCheckable(true);

    _menu->addAction(_actionNewVersion);
    _menu->addSeparator();
    _menu->addAction(_actionLowAudioLatency);
    _menu->addAction(_actionSettings);
    _menu->addSeparator();
    _menu->addAction(_actionAbout);
    _menu->addAction(_actionQuit);

    // The glyph follows the taskbar's light/dark theme.
    connect(&Theme::Manager::Instance(), &Theme::Manager::Changed, this, [this] { Repaint(); });

    _tray->setContextMenu(_menu);
    Repaint();
}

void TrayIcon::UpdateState(const Core::AirPods::State &state)
{
    _status = Status::Updating;
    _airPodsState = state;
    Repaint();
}

void TrayIcon::Unavailable()
{
    _status = Status::Unavailable;
    _airPodsState.reset();
    Repaint();
}

void TrayIcon::Disconnect()
{
    // No device is bound yet, so "Waiting for Binding" outranks "Disconnected". The scanner
    // reports itself available on every (re)start, and that must not overwrite this state.
    if (_status == Status::Unbind) {
        return;
    }

    _status = Status::Disconnected;
    _airPodsState.reset();
    Repaint();
}

void TrayIcon::Unbind()
{
    _status = Status::Unbind;
    _airPodsState.reset();
    Repaint();
}

void TrayIcon::VersionUpdateAvailable(const Core::Update::ReleaseInfo &releaseInfo)
{
    _updateReleaseInfo = releaseInfo;
    _actionNewVersion->setVisible(true);
    Repaint();
}

void TrayIcon::ShowMainWindow()
{
    emit ShowMainWindowRequested();
}

void TrayIcon::ShowContextMenu(const QPoint &position)
{
    _menu->popup(position);
}

void TrayIcon::SetReplacedByTaskbarStatus(bool replaced)
{
    _replacedByTaskbarStatus = replaced;
    UpdateVisibility();
}

// The icon only shows while the headphones are connected (and the taskbar strip is not already
// showing them). With no device bound yet it stays, so there is a way into binding and settings.
void TrayIcon::UpdateVisibility()
{
    const bool connected = _status == Status::Updating && _airPodsState.has_value();
    _tray->setVisible(_status == Status::Unbind || (connected && !_replacedByTaskbarStatus));
}

void TrayIcon::Repaint()
{
    UpdateVisibility();

    QString toolTipContent;
    Core::AirPods::Battery minBattery;

    switch (_status) {
    case Status::Unavailable:
    case Status::Disconnected:
    case Status::Unbind:
        toolTipContent = DisplayableStatus(_status);
        break;
    case Status::Updating: {
        if (!_airPodsState.has_value()) {
            break;
        }
        const auto &state = _airPodsState.value();

        toolTipContent += state.displayName;

        const auto strLeft{tr("Left")}, strRight{tr("Right")}, strCase{tr("Case")},
            strCharging{tr("charging")};

        const auto textCharging = QString{" (%1)"}.arg(strCharging),
                   textPlaceHolder = QString{"\n%1: %2%%3"};

        if (Core::AirPods::HasSingleBattery(state.model)) {
            if (state.pods.left.battery.Available()) {
                const auto batteryValue = state.pods.left.battery.Value();
                toolTipContent += textPlaceHolder.arg(tr("Battery"))
                                      .arg(batteryValue)
                                      .arg(state.pods.left.isCharging ? textCharging : QString{});
                minBattery = batteryValue;
            }
            break;
        }

        // clang-format off
        if (state.pods.left.battery.Available()) {
            const auto batteryValue = state.pods.left.battery.Value();

            toolTipContent += textPlaceHolder
                .arg(strLeft)
                .arg(batteryValue)
                .arg(state.pods.left.isCharging ? textCharging : QString{});

            minBattery = batteryValue;
        }

        if (state.pods.right.battery.Available()) {
            const auto batteryValue = state.pods.right.battery.Value();

            toolTipContent += textPlaceHolder
                .arg(strRight)
                .arg(batteryValue)
                .arg(state.pods.right.isCharging ? textCharging : QString{});

            if (minBattery.Available() && batteryValue < minBattery.Value() ||
                !minBattery.Available()) {
                minBattery = batteryValue;
            }
        }

        if (state.caseBox.battery.Available()) {
            toolTipContent += textPlaceHolder
                .arg(strCase)
                .arg(state.caseBox.battery.Value())
                .arg(state.caseBox.isCharging ? textCharging : QString{});
        }
        // clang-format on
        break;
    }
    default:
        APD_ASSERT(false);
    }

    if (_updateReleaseInfo.has_value()) {
        toolTipContent += '\n' + _actionNewVersion->text();
    }

    const auto toolTip = "AirPodsDesktop\n" + toolTipContent.trimmed();
    _tray->setToolTip(toolTip);
    emit ToolTipChanged(toolTip);

    // RepaintIcon

    std::optional<QString> iconText;

    if (minBattery.Available()) {
        const auto drawBattery = [&] {
            switch (_trayIconBatteryBehavior) {
            case Core::Settings::TrayIconBatteryBehavior::Disable:
                return false;
            case Core::Settings::TrayIconBatteryBehavior::WhenLowBattery:
                return minBattery.IsLowBattery();
            case Core::Settings::TrayIconBatteryBehavior::Always:
                return true;
            default:
                return false;
            }
        }();

        if (drawBattery) {
            iconText = QString::number(minBattery.Value());
        }
    }

    const auto &theme = Theme::Manager::Instance();
    const IconRenderState nextIconRenderState{
        .text = iconText,
        .showUpdateDot = _updateReleaseInfo.has_value(),
        .connected = _status == Status::Updating && _airPodsState.has_value(),
        .lowBattery = minBattery.Available() && minBattery.IsLowBattery(),
        .darkTaskbar = theme.IsSystemDark(),
    };

    if (_lastIconRenderState == nextIconRenderState) {
        return;
    }

    // Render every size Windows may ask for (100%-250% scaling) so the digits stay crisp instead
    // of being downscaled from one large bitmap.
    QIcon icon;
    for (const int size : {16, 20, 24, 32, 40, 48, 64}) {
        icon.addPixmap(QPixmap::fromImage(GenerateIcon(size, nextIconRenderState, theme.Accent())));
    }
    _tray->setIcon(icon);
    _lastIconRenderState = nextIconRenderState;
}

QImage TrayIcon::GenerateIcon(int size, const IconRenderState &state, const QColor &dotColor)
{
    QImage result{size, size, QImage::Format_ARGB32_Premultiplied};
    result.fill(Qt::transparent);

    QPainter painter{&result};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    // Windows draws tray glyphs plain white on a dark taskbar and near-black on a light one.
    const QColor foreground = state.darkTaskbar ? QColor{255, 255, 255} : QColor{28, 28, 28};
    const QColor lowColor = state.darkTaskbar ? QColor{255, 69, 58} : QColor{215, 0, 21};
    const qreal s = size;

    const bool hasText = state.text.has_value() && !state.text->isEmpty();

    painter.setBrush(foreground);
    if (!state.connected) {
        painter.setOpacity(0.55); // nothing connected: the same glyph, dimmed
    }

    if (!hasText) {
        const qreal inset = s * 0.08;
        DrawHeadsetGlyph(painter, QRectF{inset, inset, s - inset * 2, s - inset * 2});
    }
    else {
        const auto &text = state.text.value();

        QFont font{QStringLiteral("Segoe UI")};
        font.setWeight(size <= 24 ? QFont::Bold : QFont::DemiBold);
        font.setHintingPreference(QFont::PreferFullHinting);

        // Digits take a bit over the lower half of the square; shrink until "100" fits the width.
        qreal pixelSize = s * 0.56;
        QRectF textBox;
        for (int i = 0; i < 8; ++i) {
            font.setPixelSize(std::max(1, qRound(pixelSize)));
            textBox = QFontMetricsF{font, &result}.tightBoundingRect(text);
            if (textBox.width() <= s * 0.98) {
                break;
            }
            pixelSize *= s * 0.98 / textBox.width();
        }

        const qreal gap = std::max(1.0, s * 0.05);
        const qreal glyphHeight = s - textBox.height() - gap;
        DrawHeadsetGlyph(painter, QRectF{0, 0, s, glyphHeight});

        painter.setOpacity(1.0);
        painter.setPen(state.lowBattery ? lowColor : foreground);
        painter.setFont(font);
        painter.drawText(
            QPointF{(s - textBox.width()) / 2 - textBox.left(), s - textBox.bottom()}, text);
    }

    if (state.showUpdateDot) {
        const qreal diameter = std::max(4.0, s * 0.28);
        painter.setOpacity(1.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(dotColor);
        painter.drawEllipse(QRectF{s - diameter, 0, diameter, diameter});
    }

    return result;
}

void TrayIcon::OnNewVersionClicked()
{
    APD_ASSERT(_updateReleaseInfo.has_value());

    _actionNewVersion->setVisible(false);

    auto releaseInfo = std::move(_updateReleaseInfo.value());
    _updateReleaseInfo.reset();
    Repaint();

    emit UserUpdateRequested(releaseInfo);
}

void TrayIcon::OnSettingsClicked()
{
    if (!_settingsWindow.isVisible() ||
        _settingsWindow.GetTabCurrentIndex() == _settingsWindow.GetTabLastVisibleIndex())
    {
        _settingsWindow.SetTabIndex(0);
    }

    _settingsWindow.show();
    _settingsWindow.raise();
}

void TrayIcon::OnAboutClicked()
{
    _settingsWindow.SetTabIndex(_settingsWindow.GetTabLastVisibleIndex());
    _settingsWindow.show();
    _settingsWindow.raise();
}

void TrayIcon::OnIconClicked(QSystemTrayIcon::ActivationReason reason)
{
    ExecuteTrayActivation(GetTrayActivationAction(reason, _quickConnect.IsEnabled()));
}

void TrayIcon::ExecuteTrayActivation(TrayActivationAction action)
{
    if (action == TrayActivationAction::QuickConnect) {
        _quickConnect.Request();
        return;
    }

    if (action == TrayActivationAction::ShowMainWindow) {
        ShowMainWindow();
    }
}

void TrayIcon::OnQuickConnectOutcome(Core::QuickConnect::Outcome outcome, const QString &deviceName)
{
    QString text;
    QSystemTrayIcon::MessageIcon icon = QSystemTrayIcon::Information;

    switch (outcome) {
    case Core::QuickConnect::Outcome::Disabled:
        text = tr("Quick connection is disabled.");
        break;
    case Core::QuickConnect::Outcome::NoDevice:
        text = tr("Choose a Bluetooth audio device in Settings first.");
        icon = QSystemTrayIcon::Warning;
        break;
    case Core::QuickConnect::Outcome::DeviceUnavailable:
        text = tr("The selected device is not available. Turn it on or bring it into range.");
        icon = QSystemTrayIcon::Warning;
        break;
    case Core::QuickConnect::Outcome::AlreadyConnected:
    case Core::QuickConnect::Outcome::Connected:
        _notification->hide();
        ShowMainWindow();
        return;
    case Core::QuickConnect::Outcome::RequestStarted:
        text = tr("Connecting to %1...").arg(deviceName);
        break;
    case Core::QuickConnect::Outcome::TimedOut:
        text = tr("Connection to %1 timed out.").arg(deviceName);
        icon = QSystemTrayIcon::Warning;
        break;
    case Core::QuickConnect::Outcome::Failed:
        text = tr("Windows could not connect to %1.").arg(deviceName);
        icon = QSystemTrayIcon::Warning;
        break;
    default:
        return;
    }

    _notification->Show(
        tr("Quick connect"), text, icon == QSystemTrayIcon::Warning,
        outcome == Core::QuickConnect::Outcome::RequestStarted, _tray->geometry());
}

void TrayIcon::ShowMessage(
    const QString &title, const QString &text, QSystemTrayIcon::MessageIcon icon)
{
    _notification->Show(
        title, text, icon == QSystemTrayIcon::Warning || icon == QSystemTrayIcon::Critical, false,
        _tray->geometry());
}

void TrayIcon::OnTrayIconBatteryChanged(Core::Settings::TrayIconBatteryBehavior value)
{
    _trayIconBatteryBehavior = value;
    Repaint();
}

void TrayIcon::OnLowAudioLatencyChanged(bool enabled)
{
    _actionLowAudioLatency->setChecked(enabled);
    _settingsWindow.SetLowAudioLatencyChecked(enabled);
}

} // namespace Gui
