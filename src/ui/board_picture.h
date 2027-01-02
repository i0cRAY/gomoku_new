#pragma once

#include <QPixmap>
#include <QWidget>

#include <vector>

#include "core/board.h"
#include "core/types.h"
#include "ui/menu_model.h"

// 不能操作的棋盤圖，只用來裝飾與說明；畫法和對局的棋盤相同（ui/board_painter.h）

// U7：技能選擇畫面的效果示意圖
class SkillDiagramView : public QWidget {
public:
    explicit SkillDiagramView(SkillDiagram, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Board board;
    std::vector<Pos> zone;
    int size;
};

// 主選單左側：棋盤左下角，擺幾顆棋子
class MenuBoardView : public QWidget {
public:
    explicit MenuBoardView(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Board board;
    QPixmap wood;  // 大小改變時才重畫
};
