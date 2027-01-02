#include "ui/score_board.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QPainter>
#include <QVBoxLayout>

#include "ui/board_painter.h"
#include "ui/hud_model.h"

namespace {

constexpr int kStoneIconSize = 28;
constexpr double kStoneIconRadius = 10.0;
constexpr int kRowSpacing = 8;

// 分數列前面的棋子，和棋盤上的畫法相同
class StoneIcon : public QWidget {
public:
    explicit StoneIcon(PlayerId player) : player(player) { setFixedSize(kStoneIconSize, kStoneIconSize); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        paintStone(painter, QRectF(rect()).center(), kStoneIconRadius, player);
    }

private:
    PlayerId player;
};

QLabel* roleLabel(const char* role) {
    auto* label = new QLabel;
    label->setProperty("role", role);
    return label;
}

QFrame* ruleLine() {
    auto* line = new QFrame;
    line->setProperty("role", "rule");
    line->setFixedHeight(1);
    return line;
}

}  // namespace

ScoreBoard::ScoreBoard(QWidget* parent)
    : QWidget(parent),
      captionLabel(roleLabel("muted")),
      headlineLabel(roleLabel("headline")),
      detailLabel(new QLabel) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(captionLabel);
    layout->addWidget(headlineLabel);
    layout->addWidget(detailLabel);
    layout->addSpacing(kRowSpacing);
    layout->addWidget(ruleLine());
    for (PlayerId player : {PlayerId::Black, PlayerId::White}) {
        const auto i = static_cast<std::size_t>(player);
        sideNames[i] = new QLabel;
        scoreLabels[i] = roleLabel("score");
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 2, 0, 2);
        row->setSpacing(kRowSpacing);
        row->addWidget(new StoneIcon(player));
        row->addWidget(sideNames[i]);
        row->addStretch();
        row->addWidget(scoreLabels[i]);
        layout->addLayout(row);
        layout->addWidget(ruleLine());
    }
}

void ScoreBoard::setSideLabels(const std::array<std::string, 2>& labels) {
    for (std::size_t i = 0; i < labels.size(); ++i) {
        sideNames[i]->setText(QString::fromStdString(labels[i]));
    }
}

void ScoreBoard::setView(const PlayerView& view, const std::string& notice) {
    const PanelHeadline headline = panelHeadline(view, notice);
    captionLabel->setText(QString::fromStdString(headline.caption));
    headlineLabel->setText(QString::fromStdString(headline.value));
    detailLabel->setText(QString::fromStdString(headline.detail));
    detailLabel->setVisible(!headline.detail.empty());
    for (std::size_t i = 0; i < scoreLabels.size(); ++i) {
        scoreLabels[i]->setText(QString::number(view.scores[i]));
    }
}
