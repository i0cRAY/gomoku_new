#include <gtest/gtest.h>

#include <QImage>
#include <QPainter>

#include "ui/board_painter.h"

namespace {

QImage woodImage(int width, int height) {
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter painter(&image);
    paintWood(painter, QRectF(image.rect()));
    return image;
}

}  // namespace

// 縮放回同樣大小或重開程式時，木紋不會跳動
TEST(BoardPainterTest, U1_WoodGrainIsStable) {
    EXPECT_EQ(woodImage(200, 120), woodImage(200, 120));
}

TEST(BoardPainterTest, U1_WoodGrainCoversAreaAndIsNotFlat) {
    const QImage image = woodImage(200, 120);
    bool varied = false;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            ASSERT_GT(image.pixelColor(x, y).red(), 120) << x << "," << y;  // 沒有露出黑底，也不會深到蓋過格線
            varied = varied || image.pixel(x, y) != image.pixel(0, 0);
        }
    }
    EXPECT_TRUE(varied);
}
