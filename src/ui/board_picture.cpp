#include "ui/board_picture.h"

#include <QPainter>

#include <algorithm>
#include <utility>

#include "ui/board_painter.h"
#include "ui/style.h"

namespace {

// 示意圖取自棋盤中間，這樣四周的格線會延伸出去，不會畫成棋盤邊界
constexpr int kDiagramOffset = 4;

constexpr double kMenuCell = 58.0;
constexpr double kMenuMargin = 1.15;  // 角落的交叉點離邊緣多遠（格）

QRectF cellBox(QPointF center, double cell) {
    return QRectF(center.x() - cell / 2, center.y() - cell / 2, cell, cell);
}

// origin：(0,0) 的像素位置。超出 area 的部分由呼叫端的繪圖區域裁掉
void paintCells(QPainter& painter, QPointF origin, double cell, const Board& board, const std::vector<Pos>& zone) {
    const auto center = [&](Pos p) { return origin + QPointF(p.x, p.y) * cell; };
    for (Pos p : zone) {
        paintZoneCell(painter, cellBox(center(p), cell), PlayerId::Black, 1.0);
    }
    for (int y = 0; y < Board::kSize; ++y) {
        for (int x = 0; x < Board::kSize; ++x) {
            const Pos p{x, y};
            switch (board.at(p)) {
                case Cell::Empty: break;
                case Cell::Destroyed: paintDestroyedCell(painter, cellBox(center(p), cell)); break;
                case Cell::Black: paintStone(painter, center(p), cell * style::kStoneRadius, PlayerId::Black); break;
                case Cell::White: paintStone(painter, center(p), cell * style::kStoneRadius, PlayerId::White); break;
            }
        }
    }
}

}  // namespace

SkillDiagramView::SkillDiagramView(SkillDiagram diagram, QWidget* parent) : QWidget(parent), size(diagram.size) {
    const auto shifted = [](Pos p) { return Pos{p.x + kDiagramOffset, p.y + kDiagramOffset}; };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            board.set(shifted({x, y}), diagram.board.at({x, y}));
        }
    }
    std::transform(diagram.zone.begin(), diagram.zone.end(), std::back_inserter(zone), shifted);
    setAttribute(Qt::WA_TransparentForMouseEvents);
}

void SkillDiagramView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const double cell = static_cast<double>(std::min(width(), height())) / size;
    const double first = cell * (0.5 - kDiagramOffset);
    paintWood(painter, QRectF(rect()));
    paintGrid(painter, QPointF(first, first), cell);
    paintCells(painter, QPointF(first, first), cell, board, zone);
}

MenuBoardView::MenuBoardView(QWidget* parent) : QWidget(parent) {
    // 白方擋住黑方的四連，黑方另一條斜線還有機會
    for (Pos p : {Pos{2, 10}, Pos{3, 10}, Pos{4, 10}, Pos{5, 10}, Pos{4, 11}, Pos{3, 12}}) {
        board.set(p, Cell::Black);
    }
    for (Pos p : {Pos{6, 10}, Pos{1, 10}, Pos{4, 9}, Pos{5, 8}, Pos{3, 8}}) {
        board.set(p, Cell::White);
    }
}

void MenuBoardView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal ratio = devicePixelRatioF();
    if (wood.size() != size() * ratio) {
        wood = renderWood(size(), ratio);
    }
    painter.drawPixmap(0, 0, wood);
    const QPointF origin(kMenuCell * kMenuMargin, height() - kMenuCell * (kMenuMargin + Board::kSize - 1));
    paintGrid(painter, origin, kMenuCell);
    paintCoordinates(painter, origin, kMenuCell);
    paintCells(painter, origin, kMenuCell, board, {});
}
