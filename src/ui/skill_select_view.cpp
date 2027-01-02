#include "ui/skill_select_view.h"

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QLayout>
#include <QPainter>
#include <QVBoxLayout>

#include "ui/board_picture.h"
#include "ui/hud_model.h"
#include "ui/menu_model.h"
#include "ui/style.h"

namespace {

constexpr int kCardWidth = 240;
constexpr int kNarrowCardWidth = 184;  // M3：雙方共四張卡片
constexpr int kCardPadding = 14;
constexpr int kCardSpacing = 16;
constexpr int kColumnSpacing = 24;
constexpr int kSectionSpacing = 16;
constexpr double kCardBorder = 1.0;
constexpr double kSelectedBorder = 3.0;

QString toQString(const std::string& s) {
    return QString::fromStdString(s);
}

// 一項技能：示意圖、名稱、說明。選中時朱紅粗框
class SkillCard : public QAbstractButton {
public:
    SkillCard(SkillId skill, const SkillConfig& config, int cardWidth) {
        setCheckable(true);
        setText(toQString(skillName(skill)));  // 給輔助工具讀取；畫面上的名稱是下面的標籤
        setCursor(Qt::PointingHandCursor);
        setFixedWidth(cardWidth);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);  // 同一列的卡片一樣高

        auto* diagram = new SkillDiagramView(skillDiagram(skill, config));
        const int side = cardWidth - 2 * kCardPadding;
        diagram->setFixedSize(side, side);
        auto* name = new QLabel(text());
        name->setProperty("role", "name");
        auto* description = new QLabel(toQString(skillDescription(skill, config)));
        description->setWordWrap(true);

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(kCardPadding, kCardPadding, kCardPadding, kCardPadding);
        layout->addWidget(diagram);
        layout->addWidget(name);
        layout->addWidget(description);
        layout->addStretch();
        for (QLabel* label : {name, description}) {
            label->setAttribute(Qt::WA_TransparentForMouseEvents);  // 點文字也算點卡片
        }
    }

    // 說明會自動換行，高度要依寬度計算
    QSize sizeHint() const override { return QSize(width(), layout()->heightForWidth(width())); }
    QSize minimumSizeHint() const override { return sizeHint(); }
    bool hasHeightForWidth() const override { return false; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        QColor color = style::kRule;
        if (isChecked()) {
            color = style::kAccent;
        } else if (isEnabled() && (underMouse() || hasFocus())) {
            color = style::kInk;
        }
        const double border = isChecked() ? kSelectedBorder : kCardBorder;
        painter.setPen(QPen(color, border, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(QRectF(rect()).adjusted(border / 2, border / 2, -border / 2, -border / 2));
    }
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
};

}  // namespace

SkillSelectView::SkillSelectView(SkillConfig config, QWidget* parent)
    : QWidget(parent), config(config), columnsArea(new QWidget), statusLabel(new QLabel) {
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(kSectionSpacing);
    auto* title = new QLabel(QStringLiteral("選擇技能"));
    title->setProperty("role", "headline");
    title->setAlignment(Qt::AlignCenter);
    statusLabel->setAlignment(Qt::AlignCenter);

    auto* row = new QHBoxLayout(columnsArea);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(kColumnSpacing);
    layout->addStretch();
    layout->addWidget(title);
    layout->addWidget(columnsArea, 0, Qt::AlignCenter);
    layout->addWidget(statusLabel);
    auto* backButton = new QPushButton(QStringLiteral("回主選單"));
    layout->addWidget(backButton, 0, Qt::AlignCenter);
    layout->addStretch();
    connect(backButton, &QPushButton::clicked, this, &SkillSelectView::backToMenuRequested);  // G4b
}

void SkillSelectView::reset(const std::vector<PlayerId>& players, const std::map<PlayerId, SkillId>& defaults) {
    for (Column& c : columns) {
        delete c.box;
    }
    columns.clear();
    opponentReady = false;

    const bool bothLocal = players.size() > 1;  // M3
    auto* row = static_cast<QHBoxLayout*>(columnsArea->layout());
    for (PlayerId player : players) {
        auto* box = new QWidget;
        auto* boxLayout = new QVBoxLayout(box);
        boxLayout->setContentsMargins(0, 0, 0, 0);
        boxLayout->setSpacing(kSectionSpacing);
        if (bothLocal) {
            boxLayout->addWidget(new QLabel(toQString(sideLabel(player, players, std::nullopt))));
        }
        auto* group = new QButtonGroup(box);
        auto* cards = new QHBoxLayout;
        cards->setSpacing(kCardSpacing);
        for (SkillId skill : skillOptions()) {
            auto* card = new SkillCard(skill, config, bothLocal ? kNarrowCardWidth : kCardWidth);
            group->addButton(card, static_cast<int>(skill));
            cards->addWidget(card);
            if (const auto it = defaults.find(player); it != defaults.end() && it->second == skill) {
                card->setChecked(true);  // G4：預設選中上一局的技能
            }
        }
        boxLayout->addLayout(cards);
        auto* confirmButton = new QPushButton(QStringLiteral("確定"));
        confirmButton->setProperty("state", "ready");
        boxLayout->addWidget(confirmButton);
        row->addWidget(box);

        columns.push_back(Column{player, box, group, confirmButton});
        const std::size_t index = columns.size() - 1;

        connect(group, &QButtonGroup::idClicked, this, [this, index](int id) {
            columns[index].confirmButton->setEnabled(true);
            emit skillSelected(columns[index].player, static_cast<SkillId>(id));
        });
        connect(confirmButton, &QPushButton::clicked, this, [this, index] {
            Column& c = columns[index];
            const auto skill = checkedSkill(c);
            if (!skill) {
                return;
            }
            c.confirmed = true;
            c.box->setEnabled(false);
            c.confirmButton->setText(QStringLiteral("已確定"));
            refreshStatus();
            emit skillConfirmed(c.player, *skill);
        });
    }
    refreshStatus();
}

void SkillSelectView::setOpponentReady(bool ready) {
    opponentReady = ready;
    refreshStatus();
}

void SkillSelectView::refreshStatus() {
    bool allConfirmed = !columns.empty();
    for (Column& c : columns) {
        if (!c.confirmed) {
            c.confirmButton->setEnabled(checkedSkill(c).has_value());  // G1a：沒選不能確定
            allConfirmed = false;
        }
    }
    if (columns.size() > 1) {
        statusLabel->clear();  // M3：雙方都在本機
    } else if (allConfirmed) {
        statusLabel->setText(opponentReady ? QStringLiteral("對手已準備") : QStringLiteral("等待對手選擇…"));
    } else {
        statusLabel->setText(opponentReady ? QStringLiteral("對手已準備") : QString());
    }
}

std::optional<SkillId> SkillSelectView::checkedSkill(const Column& c) const {
    const int id = c.group->checkedId();
    if (id < 0) {
        return std::nullopt;
    }
    return static_cast<SkillId>(id);
}
