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

#include <algorithm>

#include <QByteArray>
#include <QPainter>
#include <QSvgRenderer>

namespace Gui {

// "Headphones" (duotone) from Phosphor Icons, MIT licensed:
// https://github.com/phosphor-icons/core/blob/main/LICENSE
// The view box is cropped to the drawing (x 24..232, y 24..208 of the original 256x256), so the
// glyph fills whatever box it is given.
constexpr inline qreal kHeadsetGlyphAspect = 208.0 / 184.0;

// Draws the headset in the painter's current brush color, scaled into `bounds` keeping the aspect
// ratio and centered. The cups' backing is the same color at 20% opacity, as in the original.
inline void DrawHeadsetGlyph(QPainter &painter, const QRectF &bounds)
{
    const QColor color = painter.brush().color();

    const QByteArray svg =
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="24 24 208 184"><g fill=")" +
        color.name(QColor::HexRgb).toLatin1() +
        R"("><path d="M80 144v40a16 16 0 0 1-16 16H48a16 16 0 0 1-16-16v-56h32a16 16 0 0 1 16 16m112-16a16 16 0 0 0-16 16v40a16 16 0 0 0 16 16h16a16 16 0 0 0 16-16v-56Z" opacity=".2"/>)"
        R"(<path d="M201.89 54.66A104.08 104.08 0 0 0 24 128v56a24 24 0 0 0 24 24h16a24 24 0 0 0 24-24v-40a24 24 0 0 0-24-24H40.36A88 88 0 0 1 128 40h.67a87.71 87.71 0 0 1 87 80H192a24 24 0 0 0-24 24v40a24 24 0 0 0 24 24h16a24 24 0 0 0 24-24v-56a103.4 103.4 0 0 0-30.11-73.34M64 136a8 8 0 0 1 8 8v40a8 8 0 0 1-8 8H48a8 8 0 0 1-8-8v-48Zm152 48a8 8 0 0 1-8 8h-16a8 8 0 0 1-8-8v-40a8 8 0 0 1 8-8h24Z"/></g></svg>)";

    const qreal width = std::min(bounds.width(), bounds.height() * kHeadsetGlyphAspect);
    const qreal height = width / kHeadsetGlyphAspect;
    const QRectF target{
        bounds.left() + (bounds.width() - width) / 2,
        bounds.top() + (bounds.height() - height) / 2, width, height};

    painter.save();
    painter.setOpacity(painter.opacity() * color.alphaF());
    QSvgRenderer{svg}.render(&painter, target);
    painter.restore();
}

} // namespace Gui
