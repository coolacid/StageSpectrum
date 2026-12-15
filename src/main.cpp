#include "MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("RF Coordination");
    QApplication::setApplicationName("RF Coordination");
    QApplication::setApplicationVersion(RF_APP_VERSION);
    MainWindow window;
    window.show();
    return app.exec();
}
