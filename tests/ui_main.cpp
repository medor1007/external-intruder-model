#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

void testUi(const QDir& dir, bool reopen);

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    try {
        const auto args=app.arguments();
        if (argc==3) {
            const QDir folder(args[2]);
            QLockFile lock(folder.filePath("mvn.lock"));
            lock.setStaleLockTime(0);
            if (args[1]=="locked") return lock.tryLock() ? 1 : 0;
            if (!lock.tryLock()) throw std::runtime_error("Каталог занят.");
            if (args[1]=="first" && folder.entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden).size()==1)
                testUi(folder,false);
            else if (args[1]=="again") testUi(folder,true);
            else return 1;
            return 0;
        }
        QTemporaryDir dir;
        if (!dir.isValid()) throw std::runtime_error("Нет временного каталога для теста окон.");
        auto run = [&](const QString& mode) {
            if (QProcess::execute(app.applicationFilePath(),{mode,dir.path()}) != 0)
                throw std::runtime_error("Ошибка в дочернем процессе проверки окон.");
        };
        QLockFile lock(dir.filePath("mvn.lock"));
        if (!lock.tryLock()) throw std::runtime_error("Тестовый каталог занят.");
        run("locked");
        lock.unlock();
        run("first");
        run("again");
        std::cout << "Проверка окон, блокировки каталога и повторного входа в новом процессе завершена\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
