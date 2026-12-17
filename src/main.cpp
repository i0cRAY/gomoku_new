#include <QApplication>
#include <QRandomGenerator>

#include "compose/session_factory.h"
#include "platform/qt_clock.h"
#include "ui/main_window.h"

// 組裝根（design §2.1、§4.11）：宣告順序保證時鐘比 Factory、Factory 比視窗與 Session 活得久
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QtClock clock;
    SessionFactory factory{clock, [] { return QRandomGenerator::global()->generate(); }};
    MainWindow window{factory};
    window.resize(1000, 720);
    window.show();
    return QApplication::exec();
}
