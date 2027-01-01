#include "appicons.h"
#include "apptheme.h"
#include "style/appstyle.h"
#include "mainwindow.h"
#include <QApplication>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("QNeutron");
    app.setWindowIcon(AppIcons::applicationIcon());
    app.setOrganizationName("Ananev Alexandr");
    app.setStyle(new AppStyle);
    AppTheme theme;
    theme.applySavedMode();
    MainWindow window(theme);
    window.show();
    return app.exec();
}
