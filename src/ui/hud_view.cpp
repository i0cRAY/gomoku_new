#include "ui/hud_view.h"

#include <QPainter>
#include <QShortcut>
#include <QStringList>
#include <QStyle>
#include <QVBoxLayout>

#include <utility>

#include "ui/hud_model.h"
#include "ui/style.h"

namespace {

constexpr int kSegmentGap = 3;
constexpr int kBarHeight = 18;
constexpr int kBarWidth = 240;
constexpr int kSpacing = 6;
constexpr int kSkillTextLines = 2;
constexpr int kMessageDurationMs = 2000;

QString toQString(const std::string& s) {
    return QString::fromStdString(s);
}

}  // namespace

EnergyBar::EnergyBar(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(kBarHeight);
}

void EnergyBar::setSegments(std::vector<double> newSegments) {
    segments = std::move(newSegments);
    update();
}

QSize EnergyBar::sizeHint() const {
    return QSize(kBarWidth, kBarHeight);
}

void EnergyBar::paintEvent(QPaintEvent*) {
    if (segments.empty()) {
        return;
    }
    QPainter painter(this);
    const int count = static_cast<int>(segments.size());
    const double segmentWidth = (width() - kSegmentGap * (count - 1)) / static_cast<double>(count);
    for (int i = 0; i < count; ++i) {
        const QRectF box(i * (segmentWidth + kSegmentGap), 0, segmentWidth, height());
        painter.fillRect(box, style::kRule);
        const double ratio = segments[static_cast<std::size_t>(i)];
        if (ratio > 0.0) {
            // 累積中的那一格用較淺的顏色，和已經可以用的能量分開
            painter.fillRect(QRectF(box.left(), box.top(), box.width() * ratio, box.height()),
                             ratio < 1.0 ? style::kInkMuted : style::kInk);
        }
    }
}

HudView::HudView(MatchConfig config, QKeySequence skillKey, QWidget* parent)
    : QWidget(parent),
      config(config),
      skillKey(skillKey),
      titleLabel(new QLabel),
      energyBar(new EnergyBar),
      placeLabel(new QLabel),
      skillButton(new QPushButton),
      skillLabel(new QLabel),
      messageLabel(new QLabel) {
    placeLabel->setProperty("role", "muted");
    messageLabel->setProperty("role", "message");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(kSpacing);
    layout->addWidget(titleLabel);
    layout->addWidget(energyBar);
    layout->addWidget(placeLabel);
    layout->addWidget(skillButton);
    layout->addWidget(skillLabel);
    layout->addWidget(messageLabel);

    skillButton->setFocusPolicy(Qt::NoFocus);
    skillLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setTitle(QString());

    connect(skillButton, &QPushButton::clicked, this, &HudView::skillTriggered);
    skillShortcut = new QShortcut(skillKey, this);
    connect(skillShortcut, &QShortcut::activated, this, &HudView::skillTriggered);

    messageTimer.setSingleShot(true);
    messageTimer.setInterval(kMessageDurationMs);
    connect(&messageTimer, &QTimer::timeout, messageLabel, &QLabel::clear);

    setView(view);
}

void HudView::setConfig(const MatchConfig& newConfig) {
    config = newConfig;
    setView(view);
}

void HudView::setTitle(const QString& title) {
    const QString energy = QStringLiteral("能量");
    titleLabel->setText(title.isEmpty() ? energy : title + QStringLiteral("　") + energy);
}

void HudView::setView(const PlayerView& newView) {
    view = newView;
    energyBar->setSegments(energySegments(view, config.maxEnergy));
    placeLabel->setText(isPlaceReady(view) ? QStringLiteral("可以下子") : QStringLiteral("下子間隔中…"));
    refreshSkillText();
}

void HudView::setReadOnly(bool isReadOnly) {
    readOnly = isReadOnly;
    messageLabel->setVisible(!readOnly);
    refreshSkillText();
}

void HudView::setSkillKey(QKeySequence key) {
    skillKey = key;
    skillShortcut->setKey(key);
    refreshSkillText();
}

void HudView::setTargeting(bool isTargeting) {
    targeting = isTargeting;
    refreshSkillText();
}

void HudView::showRejection(RejectReason reason) {
    if (readOnly) {
        return;
    }
    messageLabel->setText(toQString(rejectReasonText(reason)));
    messageTimer.start();
}

void HudView::refreshSkillText() {
    const QString name = toQString(skillName(view.self.skill));
    skillButton->setText(readOnly ? name : QStringLiteral("%1（%2）").arg(name, skillKey.toString()));
    const bool usable = !readOnly && isSkillButtonEnabled(view);  // U2：摧毀用過後變灰，快捷鍵也停用
    skillButton->setEnabled(usable);
    skillShortcut->setEnabled(usable);
    const char* state = "";  // 能量不足或摧毀已用過
    if (readOnly) {
        state = "readOnly";
    } else if (targeting) {
        state = "targeting";
    } else if (isSkillAvailable(view, config.skill)) {
        state = "ready";
    }
    setSkillButtonState(state);
    QStringList lines;
    if (targeting) {
        lines << toQString(targetingPrompt(view.self.skill, config.skill));
    } else {
        for (const std::string& line : {skillStatusText(view, config.skill), skillDetailText(view)}) {  // U2、S3
            if (!line.empty()) {
                lines << toQString(line);
            }
        }
    }
    skillLabel->setText(lines.join(QLatin1Char('\n')));
    // 固定高度，文字行數改變時下面的元件不會跳動
    skillLabel->setFixedHeight(skillLabel->fontMetrics().lineSpacing() * kSkillTextLines);
}

void HudView::setSkillButtonState(const char* state) {
    if (skillButton->property("state").toString() == QLatin1String(state)) {
        return;
    }
    skillButton->setProperty("state", state);
    skillButton->style()->unpolish(skillButton);  // 動態屬性改變後要重新套用樣式表
    skillButton->style()->polish(skillButton);
}
