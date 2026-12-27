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

#include "TaskbarStatus.h"
#include "TaskbarGeometry.h"

#include <QWindow>
#include <QApplication>

#include "../Core/OS/Windows.h"
#include "Theme.h"
#include "HeadsetGlyph.h"

#include <QtMath>

#include <shellapi.h>

//
// Windows 10
//
// +-------------------------------------------------------------------------------------------+
// |                                       Shell_TaryWnd                                       |
// |                  +---------------------------------------------------------+              |
// |                  |                      ReBarWindow32                      |              |
// |  Start and Pins  | +------------------------------------+ +--------------+ |  Tray Icons  |
// |                  | |           MSTaskSwWClass           | |  Our Window  | |              |
// |                  | +------------------------------------+ +--------------+ |              |
// |                  +---------------------------------------------------------+              |
// +-------------------------------------------------------------------------------------------+
//
// Windows 11
//
// +-------------------------------------------------------------------------------------------+
// |                                       Shell_TaryWnd                                       |
// | +--------------------------------------------------------------------------+              |
// | |                               ReBarWindow32                              |              |
// | |                  +------------------------------------+ +--------------+ |  Tray Icons  |
// | |  Start and Pins  |           MSTaskSwWClass           | |  Our Window  | |              |
// | |                  +------------------------------------+ +--------------+ |              |
// | +--------------------------------------------------------------------------+              |
// +-------------------------------------------------------------------------------------------+
//
// ----------
// * All these windows are the same height.
//

// Windows 11's taskbar is drawn by XAML; `ReBarWindow32` is a leftover that no longer tracks the
// task buttons. There we attach to `Shell_TrayWnd` itself and sit just left of the tray.
static std::optional<TaskBarInfo> GetTaskBarInfoWin11(HWND hShellTrayWnd)
{
    HWND hTrayNotifyWnd = FindWindowExW(hShellTrayWnd, nullptr, L"TrayNotifyWnd", nullptr);
    if (hTrayNotifyWnd == nullptr) {
        LOG(Warn, "Find window 'TrayNotifyWnd' failed.");
        return std::nullopt;
    }

    RECT rectShellTrayWnd{}, rectTrayNotifyWnd{};
    if (!GetWindowRect(hShellTrayWnd, &rectShellTrayWnd) ||
        !GetWindowRect(hTrayNotifyWnd, &rectTrayNotifyWnd))
    {
        LOG(Warn, "Failed to get the rect of the Windows 11 taskbar.");
        return std::nullopt;
    }

    using Core::OS::Windows::Window::RectToQRect;

    const auto qrectShellTrayWnd = RectToQRect(rectShellTrayWnd);
    return TaskBarInfo{
        .isHorizontal = qrectShellTrayWnd.width() > qrectShellTrayWnd.height(),
        .hShellTrayWnd = hShellTrayWnd,
        .hReBarWindow32 = nullptr,
        .hMSTaskSwWClass = nullptr,
        .rectShellTrayWnd = qrectShellTrayWnd,
        .rectTrayNotifyWnd = RectToQRect(rectTrayNotifyWnd),
    };
}

std::optional<TaskBarInfo> GetTaskBarInfo()
{
    std::optional<TaskBarInfo> result;

    do {
        HWND hShellTrayWnd = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (hShellTrayWnd == nullptr) {
            LOG(Warn, "Find window 'Shell_TrayWnd' failed.");
            break;
        }

        static const bool isWin11OrGreater = Core::OS::Windows::System::Is11OrGreater();
        if (isWin11OrGreater) {
            return GetTaskBarInfoWin11(hShellTrayWnd);
        }

        HWND hReBarWindow32 = FindWindowExW(hShellTrayWnd, nullptr, L"ReBarWindow32", nullptr);
        if (hReBarWindow32 == nullptr) {
            LOG(Warn, "Find window 'ReBarWindow32' failed.");
            break;
        }

        HWND hMSTaskSwWClass = FindWindowExW(hReBarWindow32, nullptr, L"MSTaskSwWClass", nullptr);
        if (hMSTaskSwWClass == nullptr) {
            LOG(Warn, "Find window 'MSTaskSwWClass' failed.");
            break;
        }

        RECT rectShellTrayWnd{}, rectReBarWindow32{}, rectMSTaskSwWClass{},
            rectMSTaskSwWClassForParent{};

        if (!GetWindowRect(hShellTrayWnd, &rectShellTrayWnd)) {
            LOG(Warn, "Failed to get the rect of window 'Shell_TrayWnd'.");
            break;
        }

        if (!GetWindowRect(hReBarWindow32, &rectReBarWindow32)) {
            LOG(Warn, "Failed to get the rect of window 'ReBarWindow32'.");
            break;
        }

        if (!GetWindowRect(hMSTaskSwWClass, &rectMSTaskSwWClass)) {
            LOG(Warn, "Failed to get the rect of window 'MSTaskSwWClass'.");
            break;
        }

        rectMSTaskSwWClassForParent = rectMSTaskSwWClass;
        if (MapWindowPoints(
                HWND_DESKTOP, hReBarWindow32, (POINT *)&rectMSTaskSwWClassForParent, 2) == 0)
        {
            LOG(Warn, "Failed to get the rect of the parent of window 'MSTaskSwWClass'.");
            break;
        }

        using Core::OS::Windows::Window::RectToQRect;

        auto qrectShellTrayWnd = RectToQRect(rectReBarWindow32);

        result = TaskBarInfo{
            .isHorizontal = qrectShellTrayWnd.width() > qrectShellTrayWnd.height(),
            .hShellTrayWnd = hShellTrayWnd,
            .hReBarWindow32 = hReBarWindow32,
            .hMSTaskSwWClass = hMSTaskSwWClass,
            .rectReBarWindow32 = RectToQRect(rectReBarWindow32),
            .rectMSTaskSwWClass = RectToQRect(rectMSTaskSwWClass),
            .rectMSTaskSwWClassForParent = RectToQRect(rectMSTaskSwWClassForParent),
        };

    } while (false);

    return result;
}

namespace Gui {

TaskbarStatus::TaskbarStatus(QWidget *parent) : QDialog{parent}
{
    using Utils::Qt::SetPaletteColor;

    _ui.setupUi(this);

    _isWin11OrGreater = Core::OS::Windows::System::Is11OrGreater();
    LOG(Info, "Is Windows 11 or greater: '{}'", _isWin11OrGreater);

    connect(this, &TaskbarStatus::OnSettingsChangedSafely, this, &TaskbarStatus::OnSettingsChanged);

    _updateTimer.callOnTimeout([this] { OnUpdateTimer(); });

    //
    // `Qt::FramelessWindowHint` will cause a qt internal error:
    //
    // "UpdateLayeredWindowIndirect failed for ptDst=(1346, 0), size=(80x40), dirty=(80x40 0, 0)
    // (The parameter is incorrect.)"
    //
    // It is printed at
    // Match the alpha-composition behavior of Qt's Windows backing store.
    //
    // We remove the flag `Qt::FramelessWindowHint` to make it call `BitBlt` instead of
    // `UpdateLayeredWindowIndirect`, and probably thanks to the later `setParent` call (I guess),
    // the actual effect will be the same as if the flag was set.
    //
    setWindowFlags(
        windowFlags() | Qt::Tool /* | Qt::FramelessWindowHint*/ | Qt::WindowStaysOnTopHint);
    // Windows 11 draws its XAML taskbar over any child window placed inside `Shell_TrayWnd`, so
    // there the strip is a top-most, frameless overlay that sits on the taskbar instead.
    if (_isWin11OrGreater) {
        setWindowFlags(
            windowFlags() | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating);
        // Must be set before the native window exists so it is created as a layered window.
        setAttribute(Qt::WA_TranslucentBackground);
    }

    // Lives inside the shell's taskbar window; DWM attributes are not for it.
    setProperty(Theme::Manager::kSkipDwmProperty, true);

    layout()->setContentsMargins(5, 5, 5, 5);
    // UpdatePos sizes the strip to fit the taskbar; the layout must not enforce a larger minimum.
    layout()->setSizeConstraint(QLayout::SetNoConstraint);

    // The same face and size Windows uses for the battery percentage next to the tray.
    _compactFont = QFont{QStringLiteral("Segoe UI Variable Text")};
    _compactFont.setPointSizeF(9);

    _icon.left->SetText("L");
    _icon.right->SetText("R");
    _battery.left->setBatterySize(25, 10);
    _battery.left->setShowText(false);
    _battery.right->setBatterySize(25, 10);
    _battery.right->setShowText(false);

    ApplyTheme();
    connect(
        &Theme::Manager::Instance(), &Theme::Manager::Changed, this, &TaskbarStatus::ApplyTheme);

    _ui.horizontalLayoutLeft->insertWidget(0, _icon.left);
    _ui.horizontalLayoutLeft->addWidget(_battery.left);
    _ui.horizontalLayoutRight->insertWidget(0, _icon.right);
    _ui.horizontalLayoutRight->addWidget(_battery.right);
}

TaskbarStatus::~TaskbarStatus()
{
    _isStateReady = false;
    UpdateVisible();
}

void TaskbarStatus::UpdateState(const Core::AirPods::State &state)
{
    _status = Status::Updating;
    _airPodsState = state;
    Repaint();
}

void TaskbarStatus::SetToolTip(const QString &text)
{
    setToolTip(text);
}

void TaskbarStatus::ApplyTheme()
{
    using Utils::Qt::SetPaletteColor;

    const auto &theme = Theme::Manager::Instance();
    const auto &colors = theme.Colors();

    // The taskbar follows `SystemUsesLightTheme`, which is independent of the apps theme.
    const bool darkTaskbar = theme.IsSystemDark();
    const QColor foreground = darkTaskbar ? QColor{"#FFFFFF"} : QColor{"#1B1B1B"};
    const QColor iconForeground = darkTaskbar ? QColor{"#1B1B1B"} : QColor{"#FFFFFF"};
    const QColor batteryBorder = darkTaskbar ? QColor{"#C8C8C8"} : QColor{"#5A5A5A"};

    _foreground = foreground;
    _lowBatteryColor = darkTaskbar ? QColor{255, 69, 58} : QColor{215, 0, 21};

    SetPaletteColor(_ui.labelLeft, QPalette::WindowText, foreground);
    SetPaletteColor(_ui.labelRight, QPalette::WindowText, foreground);

    for (auto *icon : {_icon.left, _icon.right}) {
        icon->SetBgColor(foreground);
        icon->SetFgColor(iconForeground);
        icon->update();
    }

    for (auto *battery : {_battery.left, _battery.right}) {
        battery->setChargingIconColor(foreground);
        battery->setBorderColor(batteryBorder);
        battery->setNormalColor(colors.batteryNormal);
        battery->setAlarmColor(colors.batteryAlarm);
        battery->setBorderRadius(3);
        battery->setBackgroundRadius(2);
    }

    update();
}

void TaskbarStatus::UpdateVisible()
{
    if (_behavior != TaskbarStatusBehavior::Disable && _isStateReady) {
        if (!_isActuallyEnabled) {
            if (Enable()) {
                SetActuallyEnabled(true);
            }
        }
    }
    else {
        if (_isActuallyEnabled) {
            if (Disable()) {
                SetActuallyEnabled(false);
            }
        }
    }
}

void TaskbarStatus::SetActuallyEnabled(bool enabled)
{
    if (_isActuallyEnabled == enabled) {
        return;
    }
    _isActuallyEnabled = enabled;
    emit ShownChanged(enabled);
}

bool TaskbarStatus::Enable()
{
    const auto optInfo = GetTaskBarInfo();
    if (!optInfo.has_value()) {
        LOG(Error, "Try to enable, but failed to `GetTaskBarInfo()`");
        return false;
    }
    const auto &info = optInfo.value();

    winId(); // makes `windowHandle()` have a value
    if (!_isWin11OrGreater) {
        windowHandle()->setParent(
            QWindow::fromWinId(reinterpret_cast<WId>(info.hReBarWindow32)));
    }

    setAttribute(Qt::WA_TranslucentBackground);
    UpdatePos(info, true);
    _isFirstTimeout = true;
    _updateTimer.start(kInitialUpdateInterval);
    show();
    if (_isWin11OrGreater) {
        UpdatePosWin11(info); // again, now that the native window is shown
    }
    return true;
}

bool TaskbarStatus::Disable()
{
    const auto optInfo = GetTaskBarInfo();
    if (!optInfo.has_value()) {
        LOG(Error, "Try to disable, but failed to `GetTaskBarInfo()`");
        return false;
    }
    const auto &info = optInfo.value();

    hide();
    _updateTimer.stop();
    UpdatePos(info, false);
    return true;
}

void TaskbarStatus::UpdatePos(const TaskBarInfo &info, bool enable)
{
    LOG(Trace, "The taskbar is '{}'", info.isHorizontal ? "horizontal" : "vertical");

    if (_isWin11OrGreater) {
        if (enable) {
            UpdatePosWin11(info);
        }
        return;
    }

    const auto &rectMSTaskSwWClassForParent = info.rectMSTaskSwWClassForParent;
    const auto &rectReBarWindow32 = info.rectReBarWindow32;
    const auto dpi = static_cast<int>(GetDpiForWindow(info.hReBarWindow32));
    const auto layout = TaskbarGeometry::CalculateLayout(
        rectReBarWindow32.size(), rectMSTaskSwWClassForParent, dpi, info.isHorizontal,
        QSize{kFixedWidth, kFixedHeight});

    if (enable) {
        if (!_isWin11OrGreater) {
            const auto &taskButtons = layout.taskButtonsNative;
            MoveWindow(
                info.hMSTaskSwWClass, taskButtons.left(), taskButtons.top(), taskButtons.width(),
                taskButtons.height(), true);
        }

        move(layout.statusLogical.topLeft());
        setFixedSize(layout.statusLogical.size());
        _cachedLength = info.isHorizontal ? rectReBarWindow32.width() : rectReBarWindow32.height();
    }
    else {
        if (!_isWin11OrGreater) {
            const auto restored = TaskbarGeometry::RestoreTaskButtons(
                rectReBarWindow32.size(), rectMSTaskSwWClassForParent, info.isHorizontal);
            MoveWindow(
                info.hMSTaskSwWClass, restored.left(), restored.top(), restored.width(),
                restored.height(), true);
        }
    }
}

void TaskbarStatus::UpdatePosWin11(const TaskBarInfo &info)
{
    const qreal scale = GetDpiForWindow(info.hShellTrayWnd) / 96.0;
    const auto &taskbar = info.rectShellTrayWnd;
    const auto &tray = info.rectTrayNotifyWnd;

    // Screen pixels, set natively: the overlay is frameless, so Qt picks the client geometry up
    // from WM_MOVE / WM_SIZE unchanged.
    const int width = qRound(
        (_behavior == TaskbarStatusBehavior::Text ? CompactWidth() : kFixedWidth) * scale);
    const int gapToTray = qRound(2 * scale);

    SetWindowPos(
        reinterpret_cast<HWND>(winId()), HWND_TOPMOST, tray.left() - width - gapToTray,
        taskbar.top(), width, taskbar.height(), SWP_NOACTIVATE);

    _cachedLength = taskbar.width();
    _cachedTrayRect = tray;
}

// Padding, glyph, gap, text, padding: laid out like the battery percentage next to the tray.
namespace {
constexpr int kCompactPadding = 6, kCompactGlyphHeight = 11, kCompactGap = 4;
} // namespace

int TaskbarStatus::CompactWidth() const
{
    const int glyphWidth = qCeil(kCompactGlyphHeight * kHeadsetGlyphAspect);
    const int textWidth = qCeil(QFontMetricsF{_compactFont}.horizontalAdvance(_compactText));
    return kCompactPadding * 2 + glyphWidth + kCompactGap + textWidth;
}

void TaskbarStatus::Unavailable()
{
    _status = Status::Unavailable;
    _airPodsState.reset();
    Repaint();
}

void TaskbarStatus::Disconnect()
{
    _status = Status::Disconnected;
    _airPodsState.reset();
    Repaint();
}

void TaskbarStatus::Unbind()
{
    _status = Status::Unbind;
    _airPodsState.reset();
    Repaint();
}

void TaskbarStatus::Repaint()
{
    switch (_status) {
    case Status::Unavailable:
    case Status::Disconnected:
    case Status::Unbind: {
        _isStateReady = false;
        break;
    }
    case Status::Updating: {
        if (!_airPodsState.has_value()) {
            _isStateReady = false;
            break;
        }
        const auto &state = _airPodsState.value();

        if (_behavior == TaskbarStatusBehavior::Text) {
            // Lowest earbud, like the tray icon; the case is only in the tooltip.
            Core::AirPods::Battery minBattery;
            for (const auto *pod : {&state.pods.left, &state.pods.right}) {
                if (pod == &state.pods.right && Core::AirPods::HasSingleBattery(state.model)) {
                    continue;
                }
                if (pod->battery.Available() &&
                    (!minBattery.Available() || pod->battery.Value() < minBattery.Value()))
                {
                    minBattery = pod->battery.Value();
                }
            }

            for (QWidget *child : std::initializer_list<QWidget *>{
                     _icon.left, _icon.right, _ui.labelLeft, _ui.labelRight, _battery.left,
                     _battery.right})
            {
                child->hide();
            }

            if (!minBattery.Available()) {
                _isStateReady = false;
                break;
            }

            const auto oldWidth = CompactWidth();
            _compactText = QString{"%1%"}.arg(minBattery.Value());
            _compactLowBattery = minBattery.IsLowBattery();
            if (_isActuallyEnabled && oldWidth != CompactWidth()) {
                if (const auto info = GetTaskBarInfo(); info.has_value()) {
                    UpdatePos(info.value(), true);
                }
            }
            update();

            _isStateReady = true;
            break;
        }

        if (state.pods.left.battery.Available()) {
            const auto batteryValue = state.pods.left.battery.Value();

            _ui.labelLeft->setText(QString{"%1%"}.arg(batteryValue));
            _battery.left->setValue(batteryValue);
            _battery.left->setCharging(state.pods.left.isCharging);

            _icon.left->show();
            if (_behavior == TaskbarStatusBehavior::Text) {
                _ui.labelLeft->show();
                _battery.left->hide();
            }
            else {
                _ui.labelLeft->hide();
                _battery.left->show();
            }
        }
        else {
            _icon.left->hide();
            _ui.labelLeft->hide();
            _battery.left->hide();
        }

        if (state.pods.right.battery.Available() &&
            !Core::AirPods::HasSingleBattery(state.model))
        {
            const auto batteryValue = state.pods.right.battery.Value();

            _ui.labelRight->setText(QString{"%1%"}.arg(batteryValue));
            _battery.right->setValue(batteryValue);
            _battery.right->setCharging(state.pods.right.isCharging);

            _icon.right->show();
            if (_behavior == TaskbarStatusBehavior::Text) {
                _ui.labelRight->show();
                _battery.right->hide();
            }
            else {
                _ui.labelRight->hide();
                _battery.right->show();
            }
        }
        else {
            _icon.right->hide();
            _ui.labelRight->hide();
            _battery.right->hide();
        }

        _isStateReady = true;
        break;
    }
    default:
        APD_ASSERT(false);
    }

    UpdateVisible();
}

void TaskbarStatus::OnUpdateTimer()
{
    const auto optInfo = GetTaskBarInfo();
    if (!optInfo.has_value()) {
        LOG(Trace, "Try to update, but failed to `GetTaskBarInfo()`");
        return;
    }
    const auto &info = optInfo.value();

    bool taskbarResized =
        _isWin11OrGreater
            ? _cachedLength != info.rectShellTrayWnd.width() ||
                  _cachedTrayRect != info.rectTrayNotifyWnd
            : _cachedLength != (info.isHorizontal ? info.rectReBarWindow32.width()
                                                  : info.rectReBarWindow32.height());
    bool needToUpdate = taskbarResized || _isFirstTimeout;

    // We update the position again at the second time after the window is displayed, because the
    // first update may cause some shifting, I guess it's `setParent` causing some weird Qt bugs.
    if (_isFirstTimeout) {
        _isFirstTimeout = false;
        _updateTimer.setInterval(_isWin11OrGreater ? kOverlayUpdateInterval : kIdleUpdateInterval);
    }

    if (taskbarResized) {
        LOG(Info, "Taskbar resized, status window need to update position");
    }

    if (needToUpdate) {
        UpdatePos(info, true);
    }

    if (_isWin11OrGreater) {
        RefreshOverlay(info);
    }
}

// The Windows 11 overlay floats above the taskbar, so it must step aside whenever the taskbar is
// not on screen (full-screen apps, an auto-hidden taskbar) and re-assert its z-order otherwise:
// clicking the taskbar or opening Start raises the taskbar over other top-most windows.
void TaskbarStatus::RefreshOverlay(const TaskBarInfo &info)
{
    if (!_isActuallyEnabled) {
        return;
    }

    bool taskbarOnScreen = true;

    QUERY_USER_NOTIFICATION_STATE notificationState{};
    if (SUCCEEDED(SHQueryUserNotificationState(&notificationState))) {
        taskbarOnScreen = notificationState != QUNS_BUSY &&
                          notificationState != QUNS_RUNNING_D3D_FULL_SCREEN &&
                          notificationState != QUNS_PRESENTATION_MODE;
    }

    MONITORINFO monitorInfo{.cbSize = sizeof(MONITORINFO)};
    if (GetMonitorInfoW(
            MonitorFromWindow(info.hShellTrayWnd, MONITOR_DEFAULTTOPRIMARY), &monitorInfo))
    {
        // An auto-hidden taskbar slides almost entirely off the monitor.
        const QRect monitor = Core::OS::Windows::Window::RectToQRect(monitorInfo.rcMonitor);
        if ((monitor & info.rectShellTrayWnd).height() < info.rectShellTrayWnd.height() / 2) {
            taskbarOnScreen = false;
        }
    }

    const auto hwnd = reinterpret_cast<HWND>(winId());
    // Hide and show through Qt, never with `ShowWindow`: a layered window gets no WM_PAINT, so Qt
    // would go on treating a natively re-shown strip as hidden and drop every later repaint,
    // leaving an old battery level on screen.
    if (!taskbarOnScreen) {
        hide();
        return;
    }
    if (!isVisible() || !IsWindowVisible(hwnd)) {
        hide(); // resynchronizes Qt if something else hid the native window
        show();
        UpdatePosWin11(info);
    }
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void TaskbarStatus::OnSettingsChanged(TaskbarStatusBehavior value)
{
    _behavior = value;
    Repaint();
}

void TaskbarStatus::paintEvent(QPaintEvent *event)
{
    QPainter painter{this};

#if defined APD_DEBUG
    if (_drawDebugBorder) {
        painter.setPen(QPen{Qt::red, 1.5f});
        painter.drawRect(rect());
    }
#endif

    //
    // Make transparent areas accept mouse events (only if we have not `setParent`)
    //
    // painter.setPen(Qt::NoPen);
    // painter.setBrush(Qt::black);
    // painter.setOpacity(0.5);
    // painter.drawRect(rect());

    if (_behavior == TaskbarStatusBehavior::Text && _isStateReady) {
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        // A nearly transparent fill keeps the whole strip clickable, not only the glyph pixels.
        painter.fillRect(rect(), QColor{0, 0, 0, 1});
        if (_hovered) {
            QColor hover = _foreground;
            hover.setAlphaF(0.08);
            painter.setPen(Qt::NoPen);
            painter.setBrush(hover);
            const int inset = std::max(2, height() / 8);
            painter.drawRoundedRect(QRectF{rect().adjusted(0, inset, 0, -inset)}, 4, 4);
        }

        const qreal glyphWidth = kCompactGlyphHeight * kHeadsetGlyphAspect;
        const QRectF glyphRect{
            (qreal)kCompactPadding, (height() - kCompactGlyphHeight) / 2.0, glyphWidth,
            (qreal)kCompactGlyphHeight};
        painter.setBrush(_foreground);
        DrawHeadsetGlyph(painter, glyphRect);

        painter.setPen(_compactLowBattery ? _lowBatteryColor : _foreground);
        painter.setFont(_compactFont);
        painter.drawText(
            QRectF{glyphRect.right() + kCompactGap, 0, (qreal)width(), (qreal)height()},
            Qt::AlignLeft | Qt::AlignVCenter, _compactText);
        return;
    }

    QDialog::paintEvent(event);
}

void TaskbarStatus::enterEvent(QEnterEvent *event)
{
    _hovered = true;
    update();
    QDialog::enterEvent(event);
}

void TaskbarStatus::leaveEvent(QEvent *event)
{
    _hovered = false;
    update();
    QDialog::leaveEvent(event);
}

void TaskbarStatus::mouseReleaseEvent(QMouseEvent *event)
{
    const auto button = event->button();

    if (button == Qt::LeftButton) {
#if defined APD_DEBUG
        _drawDebugBorder = !_drawDebugBorder;
        LOG(Debug, "_drawDebugBorder: {}", _drawDebugBorder);
        repaint();
#endif
        emit ShowMainWindowRequested();
    }
    else if (button == Qt::RightButton) {
        emit ShowTrayMenuRequested(event->globalPosition().toPoint());
    }

    QDialog::mouseReleaseEvent(event);
}

} // namespace Gui
