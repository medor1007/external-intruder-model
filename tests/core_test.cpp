#include "auth.h"
#include "scenario.h"
#include <QApplication>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

void testStore();
void testModel();

namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error("Не выполнена проверка учётных данных или полей.");
}
template<typename F> void reject(F action) {
    try { action(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Некорректное значение было принято.");
}
void testAccess() {
    QTemporaryDir dir;
    require(dir.isValid());
    Access access(dir.path());
    require(access.needsSetup());
    reject([&]{ access.setup("   "); });
    const auto sample = QStringLiteral("Учебный пример для проверки");
    access.setup(sample);
    require(!access.needsSetup() && !access.verify("ошибка") && Access(dir.path()).verify(sample));
    reject([&]{ access.setup("другой"); });
    QFile f(dir.filePath("credentials.bin"));
    require(f.open(QIODevice::ReadWrite) && !f.readAll().contains(sample.toUtf8()));
    require(f.resize(10));
    f.close();
    reject([&]{ access.verify(sample); });
    require(f.remove());
    QFile data(dir.filePath("scenarios.bin"));
    require(data.open(QIODevice::WriteOnly));
    reject([&]{ access.needsSetup(); });
}
void testFields() {
    for (int c : {0, 1, 3, 4, 5, 6, 8}) {
        QString s(limit(c),'A');
        require(checkedText("  " + s, c) == s);
        reject([&]{ checkedText(s + "Б", c); });
        reject([&]{ checkedText("  ", c); });
        reject([&]{ checkedText("тест\nпример", c); });
    }
    Scenario s {"А","Б",1,"Ц","Р","П","М",true,"Т"};
    for (int level = 1; level <= 4; ++level) {
        s.level = level;
        require(validated(s).level == level);
    }
    s.level = 5;
    reject([&]{ validated(s); });
    require(normalized(" Библиотека ") == normalized("БИБЛИОТЕКА"));
}
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    try {
        testFields(); std::cout << "Поля и ключ проверены\n";
        testAccess(); std::cout << "Вход и первичная настройка проверены\n";
        testStore(); std::cout << "Хранение и сохранность проверены\n";
        testModel(); std::cout << "Построение модели проверено\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
