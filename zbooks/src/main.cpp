#include <QApplication>
#include "ui/MainWindow.h"
#include "ui/Theme.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("ZBooks");
    app.setOrganizationName("ZBooks");
    theme::apply(app);

    MainWindow w;
    w.resize(1100, 720);
    w.show();
    return app.exec();
}
