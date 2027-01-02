#include "ui/style.h"

namespace style {

QString gamePanelSheet() {
    return QStringLiteral(R"(
        #gamePanel { background: %1; }
        #gamePanel QLabel { color: %2; font-size: 13px; }
        #gamePanel QLabel[role="muted"] { color: %3; }
        #gamePanel QLabel[role="message"] { color: %5; }
        #gamePanel QLabel[role="headline"] { font-size: 34px; font-weight: bold; }
        #gamePanel QLabel[role="score"] { font-size: 24px; font-weight: bold; }
        #gamePanel QFrame[role="rule"] { background: %4; border: none; }
        #gamePanel QPushButton {
            color: %2; background: transparent; border: 1px solid %2; border-radius: 2px;
            font-size: 13px; padding: 6px 8px;
        }
        #gamePanel QPushButton:hover { background: %4; }
        #gamePanel QPushButton:disabled { color: %3; background: transparent; border-color: %4; }
        #gamePanel QPushButton[state="ready"] { color: %1; background: %2; }
        #gamePanel QPushButton[state="targeting"] { color: %1; background: %5; border-color: %5; }
        #gamePanel QPushButton[state="readOnly"] { color: %2; border-color: %4; }
    )")
        .arg(kPaper.name(), kInk.name(), kInkMuted.name(), kRule.name(), kAccent.name());
}

}  // namespace style
