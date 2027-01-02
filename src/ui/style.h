#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

// 介面樣式（design §4.10）：木頭色只用在棋盤，其餘是墨黑與米白，朱紅只標示重點。
// 元件不自己寫色碼，都從這裡取。
namespace style {

// 重點：最後一手、拒絕、消除、摧毀預覽
inline const QColor kAccent(179, 38, 30);

// 棋盤以外：米白底、墨黑字
inline const QColor kPaper(247, 244, 236);
inline const QColor kInk(33, 30, 27);
inline const QColor kInkMuted(112, 105, 94);  // 次要文字、累積中的能量
inline const QColor kRule(219, 212, 198);     // 分隔線、空的能量格

// 棋盤
inline const QColor kWood(207, 160, 98);
inline const QColor kWoodDark(138, 90, 40);
inline const QColor kWoodLight(240, 204, 146);
inline const QColor kGridLine(60, 40, 20);
inline const QColor kCoordinate(107, 70, 31);
inline const QColor kDestroyedFill(74, 52, 34);
inline const QColor kDestroyedLine(92, 67, 45);
inline const QColor kStoneShadow(50, 25, 5, 26);

// 棋子由亮部到暗部
inline const QColor kBlackStoneLight(74, 72, 69);
inline const QColor kBlackStoneMiddle(36, 34, 32);
inline const QColor kBlackStoneDark(16, 15, 14);
inline const QColor kWhiteStoneLight(253, 252, 248);
inline const QColor kWhiteStoneMiddle(239, 236, 227);
inline const QColor kWhiteStoneDark(201, 196, 182);

// 禁區底色：黑方的偏黑、白方的偏白（最濃時的不透明度）
inline const QColor kBlackZone(25, 22, 20, 107);
inline const QColor kWhiteZone(255, 253, 246, 153);

// 以格距為單位
inline constexpr double kStoneRadius = 0.45;
inline constexpr double kStarRadius = 0.08;
inline constexpr double kLastPlacedRadius = 0.09;
inline constexpr double kCoordinateOffset = 0.72;  // 座標文字離最外圈格線多遠
inline constexpr double kCoordinateFont = 0.28;

// 像素
inline constexpr double kGridWidth = 1.0;
inline constexpr double kBorderWidth = 1.8;

// 整個程式的樣式表，套在主視窗上，對話框等子視窗會一起套用。
// 用動態屬性選擇樣式：role（標籤、分隔線）與 state（按鈕）
QString appSheet();
// 下拉選單、數字框與核取方塊由系統畫，只換顏色
QPalette inputPalette();

}  // namespace style
