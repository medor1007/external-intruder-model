#include "auth.h"
#include "mainwindow.h"
#include <QApplication>
#include <QDir>
#include <QLibraryInfo>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTranslator>
#include <stdexcept>
#include <sys/stat.h>

int main(int argc, char** argv) {
    ::umask(0077);
    QApplication app(argc, argv);
    app.setApplicationName("mvn");
    app.setApplicationDisplayName("Модель внешнего нарушителя");
    QTranslator translator;
    if (translator.load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&translator);
    try {
        QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        if (QFileInfo(dir.path()).isSymLink() || !dir.mkpath("."))
            throw std::runtime_error("Не удалось открыть рабочий каталог. Проверьте права доступа.");
        QLockFile lock(dir.filePath("mvn.lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock())
            throw std::runtime_error("Каталог недоступен или программа уже открыта.");
        Access access(dir.path());
        if (!login(nullptr,access)) return 0;
        MainWindow window(dir.path());
        window.show();
        return app.exec();
    } catch (const std::exception& e) {
        QMessageBox::critical(nullptr,"Ошибка запуска",QString::fromUtf8(e.what()));
        return 1;
    }
}
