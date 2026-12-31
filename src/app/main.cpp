#include "apptheme.h"
#include "style/appstyle.h"
#include "mainwindow.h"
#include <QApplication>
#include <QIcon>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("QNeutron");
    QIcon icon;
#ifdef Q_OS_MACOS
    // Trim only the outer Dock margins, leaving the bundle artwork intact.
    const QIcon bundleIcon(QCoreApplication::applicationDirPath() + "/../Resources/qneutron.icns");
    const auto tile = bundleIcon.pixmap(1024);
    if (!tile.isNull()) {
        const int margin = qRound(tile.width() * (1.0 - 1.0 / 1.08) / 2.0);
        icon = QIcon(tile.copy(tile.rect().adjusted(margin, margin, -margin, -margin)));
    }
#endif
    if (icon.isNull())
        icon = QIcon(":/icons/QNeutron.png");
    app.setWindowIcon(icon);
    app.setOrganizationName("Ananev Alexandr");
    app.setStyle(new AppStyle);
    AppTheme theme;
    theme.applySavedMode();
    MainWindow window(theme);
    window.show();
    return app.exec();
}
