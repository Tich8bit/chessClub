#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    if (QTranslator qtTranslator; qtTranslator.load(QStringLiteral("qt_ru"),
        QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QApplication::installTranslator(&qtTranslator);
    }

    if (QTranslator qtBaseTranslator; qtBaseTranslator.load(QStringLiteral("qtbase_ru"),
            QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QApplication::installTranslator(&qtBaseTranslator);
    }

    const int mode = MainWindow::startupChoice();
    if (mode < 0) {
        return 0;
    }

    MainWindow w(QStringLiteral("Гамбит"));
    w.applyStartup(mode);
    w.show();
    return QApplication::exec();
}