#include "ui/board_painter.h"

#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <random>

#include "core/board.h"
#include "ui/board_geometry.h"
#include "ui/style.h"

namespace {

// 木紋：由上到下一條條略為起伏的線，深淺、粗細與間距隨機
constexpr std::uint32_t kGrainSeed = 7;
constexpr double kGrainMargin = 20.0;
constexpr double kGrainStep = 12.0;       // 每條線的取樣間隔
constexpr double kGrainMinGap = 3.0;
constexpr double kGrainGapRange = 9.0;
constexpr double kGrainMinWidth = 0.6;
constexpr double kGrainWidthRange = 2.4;
constexpr double kGrainMinAmplitude = 2.0;
constexpr double kGrainAmplitudeRange = 3.0;
constexpr double kGrainPhaseRange = 0.5;
constexpr int kGrainMinAlpha = 14;
constexpr double kGrainAlphaRange = 30.0;
constexpr double kDarkGrainRatio = 2.0 / 3.0;

// 棋子的亮部與影子，以半徑為單位（kShadowSpread 為像素）
constexpr int kShadowLayers = 3;
constexpr double kShadowSpread = 0.9;
const QPointF kShadowOffset(0.06, 0.12);
const QPointF kHighlightOffset(-0.35, -0.4);
constexpr double kHighlightReach = 1.5;
constexpr double kBlackMiddle = 0.45;
constexpr double kWhiteMiddle = 0.6;

constexpr Pos kStarPoints[] = {{3, 3}, {11, 3}, {7, 7}, {3, 11}, {11, 11}};

}  // namespace

void paintWood(QPainter& painter, const QRectF& area) {
    painter.save();
    painter.setClipRect(area);
    painter.fillRect(area, style::kWood);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);

    std::mt19937 rng(kGrainSeed);
    // 不用 std::uniform_real_distribution：各平台的結果不一定相同
    const auto random = [&rng] { return rng() / static_cast<double>(std::mt19937::max()); };
    double y = area.top() - kGrainMargin;
    while (y < area.bottom() + kGrainMargin) {
        const double phase = random() * kGrainPhaseRange;
        const double amplitude = kGrainMinAmplitude + random() * kGrainAmplitudeRange;
        const auto height = [&](double x) {
            return y + amplitude * std::sin(x / 210 + y / 170 + phase) + 1.5 * std::sin(x / 67 + y / 90);
        };
        QPainterPath line(QPointF(area.left() - kGrainStep, height(area.left() - kGrainStep)));
        for (double x = area.left(); x <= area.right() + kGrainStep; x += kGrainStep) {
            line.lineTo(x, height(x));
        }
        QColor color = random() < kDarkGrainRatio ? style::kWoodDark : style::kWoodLight;
        color.setAlpha(kGrainMinAlpha + static_cast<int>(random() * kGrainAlphaRange));
        painter.setPen(QPen(color, kGrainMinWidth + random() * kGrainWidthRange));
        painter.drawPath(line);
        y += kGrainMinGap + random() * kGrainGapRange;
    }
    painter.restore();
}

QPixmap renderWood(QSize size, qreal devicePixelRatio) {
    QPixmap wood(size * devicePixelRatio);
    wood.setDevicePixelRatio(devicePixelRatio);
    QPainter painter(&wood);
    paintWood(painter, QRectF(QPointF(0, 0), QSizeF(size)));
    return wood;
}

void paintGrid(QPainter& painter, QPointF origin, double cell) {
    constexpr int kLast = Board::kSize - 1;
    const auto at = [&](int x, int y) { return origin + QPointF(x, y) * cell; };
    for (int i = 0; i <= kLast; ++i) {
        const bool border = i == 0 || i == kLast;
        painter.setPen(QPen(style::kGridLine, border ? style::kBorderWidth : style::kGridWidth));
        painter.drawLine(at(i, 0), at(i, kLast));
        painter.drawLine(at(0, i), at(kLast, i));
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(style::kGridLine);
    for (Pos star : kStarPoints) {
        painter.drawEllipse(at(star.x, star.y), cell * style::kStarRadius, cell * style::kStarRadius);
    }
}

void paintCoordinates(QPainter& painter, QPointF origin, double cell) {
    QFont font = painter.font();
    font.setPixelSize(std::max(1, static_cast<int>(cell * style::kCoordinateFont)));
    painter.setFont(font);
    painter.setPen(style::kCoordinate);
    const auto drawLabel = [&](double x, double y, const std::string& text) {
        const QPointF center = origin + QPointF(x, y) * cell;
        painter.drawText(QRectF(center.x() - cell / 2, center.y() - cell / 2, cell, cell), Qt::AlignCenter,
                         QString::fromStdString(text));
    };
    for (int i = 0; i < Board::kSize; ++i) {
        drawLabel(i, Board::kSize - 1 + style::kCoordinateOffset, columnLabel(i));
        drawLabel(-style::kCoordinateOffset, i, rowLabel(i));
    }
}

void paintStone(QPainter& painter, QPointF center, double radius, PlayerId player) {
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(style::kStoneShadow);
    for (int i = kShadowLayers; i > 0; --i) {
        const double r = radius + i * kShadowSpread;
        painter.drawEllipse(center + kShadowOffset * radius, r, r);
    }
    const bool black = player == PlayerId::Black;
    QRadialGradient shade(center + kHighlightOffset * radius, radius * kHighlightReach);
    shade.setColorAt(0.0, black ? style::kBlackStoneLight : style::kWhiteStoneLight);
    shade.setColorAt(black ? kBlackMiddle : kWhiteMiddle, black ? style::kBlackStoneMiddle : style::kWhiteStoneMiddle);
    shade.setColorAt(1.0, black ? style::kBlackStoneDark : style::kWhiteStoneDark);
    painter.setBrush(shade);
    painter.drawEllipse(center, radius, radius);
    painter.restore();
}

void paintDestroyedCell(QPainter& painter, const QRectF& box) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);  // 相鄰的格子之間不留縫
    painter.fillRect(box, style::kDestroyedFill);
    painter.setPen(QPen(style::kDestroyedLine, style::kGridWidth));
    const QPointF c = box.center();
    painter.drawLine(QPointF(box.left(), c.y()), QPointF(box.right(), c.y()));
    painter.drawLine(QPointF(c.x(), box.top()), QPointF(c.x(), box.bottom()));
    painter.restore();
}

void paintZoneCell(QPainter& painter, const QRectF& box, PlayerId owner, double opacity) {
    QColor color = owner == PlayerId::Black ? style::kBlackZone : style::kWhiteZone;
    color.setAlphaF(static_cast<float>(color.alphaF() * opacity));
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(box, color);
    painter.restore();
}
