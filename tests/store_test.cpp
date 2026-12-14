#include "store.h"

#include <QFile>
#include <QTemporaryDir>
#include <csignal>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
void require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

void expectFailure(const std::function<void()>& action)
{
    try {
        action();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("Ошибочная операция с файлом принята.");
}

QByteArray readFile(const QString& path)
{
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), "Не удалось открыть тестовый файл.");
    return f.readAll();
}

void writeFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush(),
            "Не удалось подготовить копию для проверки.");
}

int rows(const Store& store, bool selected = false)
{
    int count = 0;
    store.scan([&](qint64 i, const Scenario&) {
        require(i == count, "Неверный индекс в файле.");
        ++count;
    }, selected);
    return count;
}

// Только дочернему процессу разрешено записать не более 64 байт в новый файл.
// Проверяем отказ записи, прерывание до замены и аварийный выход после замены.
enum class Interruption { WriteFailure, BeforeCommit, AfterCommit };

void interruptUpdate(Store& store, const Scenario& changed, Interruption mode)
{
    const pid_t pid = ::fork();
    require(pid >= 0, "Не удалось создать процесс для проверки отказа записи.");
    if (pid == 0) {
        if (mode != Interruption::AfterCommit) {
            const rlimit maximum {64, 64};
            if (::setrlimit(RLIMIT_FSIZE, &maximum) != 0)
                ::_exit(2);
            if (mode == Interruption::WriteFailure)
                std::signal(SIGXFSZ, SIG_IGN);
            else
                std::signal(SIGXFSZ, [](int) { ::_exit(77); }); // Без деструкторов и дампа памяти.
        }
        try {
            store.replace(1, changed);
        } catch (const std::runtime_error&) {
            ::_exit(mode == Interruption::WriteFailure ? 0 : 3);
        }
        if (mode == Interruption::AfterCommit)
            ::kill(::getpid(), SIGKILL);
        ::_exit(4);
    }
    int status = 0;
    require(::waitpid(pid, &status, 0) == pid, "Не получен статус дочернего процесса.");
    if (mode == Interruption::AfterCommit)
        require(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL, "Не воспроизведён сбой после замены.");
    else
        require(WIFEXITED(status) && WEXITSTATUS(status) == (mode == Interruption::WriteFailure ? 0 : 77),
                "Сбой записи остался незамеченным.");
}
} // namespace

void testStore()
{
    QTemporaryDir dir;
    require(dir.isValid(), "Не удалось создать временный каталог для теста.");
    const QString main = dir.filePath("scenarios.bin");
    const QString selection = dir.filePath("selected.bin");
    Store store(dir.path());
    require(!store.exists() && !store.exists(true), "Начальное состояние файлов.");
    expectFailure([&] { rows(store); });
    expectFailure([&] { rows(store, true); });
    store.create();
    require(store.exists() && rows(store) == 0, "Ошибка создания пустого файла.");
    expectFailure([&] { store.create(); });

    Scenario first {"Библиотека", "Мошенник", 1, "Получение личных данных", "Профили читателей",
                    "Утечка данных", "Двухфакторный вход", true, "Есть данные читателей."};
    Scenario second = first;
    second.resource = "История";
    Scenario third {"Библиотека", "Конкурент", 2, "Срыв обслуживания", "Каталог", "Простой",
                    "Резервный сервис", true, "Возможна остановка выдачи."};
    Scenario inactive = first;
    inactive.relevant = false;
    inactive.resource = "Оплата";
    Scenario archive = first;
    archive.object = "Архив";
    store.append(first);
    store.append(second);
    store.append(third);
    store.append(inactive);
    store.append(archive);
    require(rows(store) == 5, "Ошибка добавления.");
    const QByteArray before = readFile(main);
    expectFailure([&] { store.remove(-1); });
    expectFailure([&] { store.replace(5, first); });
    expectFailure([&] { store.append(Scenario{}); });
    require(readFile(main) == before, "Ошибочный запрос изменил файл.");

    second.resource = "История выдачи";
    interruptUpdate(store, second, Interruption::WriteFailure);
    require(readFile(main) == before, "Сбой записи изменил исходные данные.");
    interruptUpdate(store, second, Interruption::BeforeCommit);
    require(readFile(main) == before, "Прерывание до замены изменило исходный файл.");
    interruptUpdate(store, second, Interruption::AfterCommit);
    const QByteArray saved = readFile(main);
    require(saved != before && rows(Store(dir.path())) == 5, "Правка не сохранилась после прерывания.");
    store.append(first);
    store.remove(5);
    require(readFile(main) == saved, "Удаление последней записи затронуло другие записи.");
    require(store.select(" БИБЛИОТЕКА ") == 3 && rows(Store(dir.path()), true) == 3,
            "Неверное количество записей в выборке.");
    store.scan([&](qint64 i, const Scenario& s) {
        const Scenario& expected = i == 0 ? first : (i == 1 ? second : third);
        for (int c = 0; c < 9; ++c)
            require(field(s, c) == field(expected, c), "Ошибка чтения поля выборки.");
    }, true);
    require(store.select("Школа") == 0 && rows(store, true) == 0, "Не очищена пустая выборка.");
    require(readFile(main) == saved, "Выборка изменила исходные данные.");
    store.select("Библиотека");
    const QByteArray previous = readFile(selection);

    auto rejectCorrupt = [&](QByteArray broken) {
        writeFile(main, broken);
        expectFailure([&] { rows(store); });
        expectFailure([&] { store.remove(1); });
        expectFailure([&] { store.select("Архив"); });
        require(readFile(main) == broken && readFile(selection) == previous,
                "Повреждённые данные перезаписали один из файлов.");
    };
    rejectCorrupt({});
    rejectCorrupt(previous);
    rejectCorrupt(saved.left(saved.size() - 3));
    rejectCorrupt(saved + 'x');
    rejectCorrupt(saved.left(4) + char(2) + saved.mid(5));
    rejectCorrupt(saved.left(9) + QByteArray(4, char(0xff)) + saved.mid(13));
    rejectCorrupt(saved.left(13) + QByteArray(4, char(0xff)) + saved.mid(17));
    rejectCorrupt(saved.left(17) + char(0xff) + saved.mid(18));
    writeFile(main, saved);
    if (::geteuid() != 0) {
        require(QFile::setPermissions(main, QFileDevice::WriteOwner), "Не удалось запретить чтение.");
        expectFailure([&] { rows(store); });
        require(QFile::setPermissions(main, QFileDevice::ReadOwner), "Не удалось запретить запись.");
        expectFailure([&] { store.remove(2); });
        require(QFile::setPermissions(main, QFileDevice::ReadOwner | QFileDevice::WriteOwner),
                "Не удалось восстановить права.");
    }
    require(QFile::remove(selection) && QFile::link(main, selection), "Не создана тестовая ссылка.");
    expectFailure([&] { store.select("Библиотека"); });
    expectFailure([&] { rows(store, true); });
    require(readFile(main) == saved, "Ошибка после отказа в доступе.");
}
