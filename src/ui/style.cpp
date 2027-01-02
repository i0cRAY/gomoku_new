#include "ui/style.h"

namespace style {

QString appSheet() {
    return QStringLiteral(R"(
        QMainWindow, QDialog { background: %1; }
        QStatusBar { background: %1; color: %3; }
        QLabel, QCheckBox { color: %2; font-size: 13px; }
        QLabel:disabled { color: %3; }
        QLabel[role="muted"] { color: %3; }
        QLabel[role="message"] { color: %5; }
        QLabel[role="title"] { font-size: 40px; font-weight: bold; }
        QLabel[role="headline"] { font-size: 34px; font-weight: bold; }
        QLabel[role="score"] { font-size: 24px; font-weight: bold; }
        QLabel[role="name"] { font-size: 18px; font-weight: bold; }
        QFrame[role="rule"] { background: %4; border: none; }
        QPushButton {
            color: %2; background: transparent; border: 1px solid %2; border-radius: 2px;
            font-size: 13px; padding: 6px 8px; min-width: 64px;
        }
        QPushButton:hover, QPushButton:focus { background: %4; }
        QPushButton:disabled { color: %3; background: transparent; border-color: %4; }
        QPushButton[state="ready"] { color: %1; background: %2; }
        QPushButton[state="ready"]:focus, QPushButton[state="ready"]:hover { background: %3; }
        QPushButton[state="ready"]:disabled { color: %3; background: %4; border-color: %4; }
        QPushButton[state="targeting"] { color: %1; background: %5; border-color: %5; }
        QPushButton[state="readOnly"] { color: %2; border-color: %4; }
        QPushButton[state="link"] { color: %3; border: none; padding: 4px 0; text-align: left; }
        QPushButton[state="link"]:hover, QPushButton[state="link"]:focus {
            color: %2; background: transparent; text-decoration: underline;
        }
        QComboBox QAbstractItemView {
            color: %2; background: %1; selection-color: %1; selection-background-color: %2;
        }
    )")
        .arg(kPaper.name(), kInk.name(), kInkMuted.name(), kRule.name(), kAccent.name());
}

QPalette inputPalette() {
    QPalette palette;
    palette.setColor(QPalette::Window, kPaper);
    palette.setColor(QPalette::Base, kPaper);
    palette.setColor(QPalette::Button, kPaper);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        palette.setColor(role, kInk);
        palette.setColor(QPalette::Disabled, role, kInkMuted);
    }
    palette.setColor(QPalette::Highlight, kInk);
    palette.setColor(QPalette::HighlightedText, kPaper);
    return palette;
}

}  // namespace style
