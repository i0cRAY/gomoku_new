#pragma once

#include <QLabel>
#include <QWidget>

#include <array>
#include <string>

#include "core/player_view.h"

// 資訊欄上半部（公開資訊，E5）：剩餘時間或目標分數（U8）、倒數（G2）、勝負（U6），
// 以及黑白各一列的分數（U8），並標出自己執哪一色（U2）
class ScoreBoard : public QWidget {
    Q_OBJECT
public:
    explicit ScoreBoard(QWidget* parent = nullptr);
    void setSideLabels(const std::array<std::string, 2>& labels);  // 以 PlayerId 為索引
    void setView(const PlayerView&, const std::string& notice);

private:
    QLabel* captionLabel;
    QLabel* headlineLabel;
    QLabel* detailLabel;
    std::array<QLabel*, 2> sideNames;
    std::array<QLabel*, 2> scoreLabels;
};
