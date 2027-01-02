#pragma once

#include <optional>
#include <string>

#include "core/types.h"

// 棋盤在元件中的位置計算（純計算，不依賴 Qt，方便測試）。
// 棋盤置中，四周各留一格的邊距，所以 15 條線佔 (kSize - 1 + 2) 格。
class BoardGeometry {
public:
    struct Point {
        double x;
        double y;
    };
    struct Square {
        double x;
        double y;
        double side;
    };

    BoardGeometry(int width, int height);

    double cellSize() const { return cell; }
    Point cellCenter(Pos p) const;
    // 點擊位置換成最近的交叉點；離棋盤最外圈的線超過半格時回傳 nullopt（U1）
    std::optional<Pos> pixelToCell(double x, double y) const;
    // 整個棋盤（含四周邊距）所佔的正方形（U13）
    Square boardArea() const;

private:
    double cell;
    double originX;
    double originY;
};

// U1：座標文字。x = 0–14 為 A–O；y = 0–14 為 15–1（B1：y = 0 在最上面）
std::string columnLabel(int x);
std::string rowLabel(int y);
