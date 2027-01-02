#pragma once

#include <QPainter>
#include <QPixmap>
#include <QRectF>

#include "core/types.h"

// 棋盤各部分的畫法（design §4.10），棋盤與技能選擇的示意圖共用。顏色與比例取自 ui/style.h。

// 木紋；seed 固定，同樣大小每次都一樣
void paintWood(QPainter&, const QRectF& area);
// 先畫成圖片存起來用，動畫播放時不必重算
QPixmap renderWood(QSize, qreal devicePixelRatio);
// 15×15 的格線與星位；origin 是 (0,0) 的像素位置，超出畫面的部分不會顯示
void paintGrid(QPainter&, QPointF origin, double cell);
// U1：下方 A–O、左側 15–1
void paintCoordinates(QPainter&, QPointF origin, double cell);
// 有亮部與影子的棋子；radius 以像素為單位
void paintStone(QPainter&, QPointF center, double radius, PlayerId);
// 已摧毀的格子（B4、U9）；box 是以交叉點為中心、一格大小的方框
void paintDestroyedCell(QPainter&, const QRectF& box);
// 禁區底色（U9）；opacity 1.0 → 0.0
void paintZoneCell(QPainter&, const QRectF& box, PlayerId owner, double opacity);
