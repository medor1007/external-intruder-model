#include "model.h"
#include "store.h"

#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <stdexcept>

namespace {
void require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

QByteArray contents(const QString& path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "К12. Не удалось прочитать файл для сверки.");
    return file.readAll();
}

// Внутри обработчиков Qt не бросаем исключения. Проверяем результат после закрытия.
void checkWindows(const Store& store, const QString& secondReason)
{
    bool summaryOK = false, sourcesOK = false, competitorOK = false;
    QTimer::singleShot(0, [&] {
        auto* dialog = QApplication::activeModalWidget();
        if (!dialog)
            return;
        auto* types = dynamic_cast<QTreeWidget*>(dialog->findChild<QObject*>("modelTypes"));
        auto* text = dynamic_cast<QTextBrowser*>(dialog->findChild<QObject*>("modelSummary"));
        auto* button = dynamic_cast<QPushButton*>(dialog->findChild<QObject*>("sourceButton"));
        if (types && text && button && types->topLevelItemCount() == 2) {
            summaryOK = types->currentItem() == types->topLevelItem(0)
                     && text->toPlainText().contains("Внешний")
                     && text->toPlainText().contains("Профили читателей, История выдачи");
            QTimer::singleShot(0, [&] {
                auto* source = QApplication::activeModalWidget();
                if (!source || source == dialog)
                    return;
                if (auto* detail = dynamic_cast<QPlainTextEdit*>(source->findChild<QObject*>("sourceText"))) {
                    const QString data = detail->toPlainText();
                    sourcesOK = data.contains("Профили читателей")
                             && data.contains("Двухфакторный вход")
                             && data.contains("Базовые навыки. В профилях есть личные данные.")
                             && data.contains("История выдачи")
                             && data.contains("Ограничение доступа")
                             && data.contains(secondReason)
                             && !data.contains("Архив") && !data.contains("Оплата")
                             && !data.contains("Конкурент");
                }
                source->close();
            });
            button->click();
            types->setCurrentItem(types->topLevelItem(1));
            competitorOK = text->toPlainText().contains("Конкурент")
                        && text->toPlainText().contains("Резервный сервис")
                        && !text->toPlainText().contains("Мошенник");
        }
        dialog->close();
    });
    showModel(nullptr, store, "Библиотека");
    require(summaryOK && sourcesOK && competitorOK, "К12. Проверьте окно модели и исходные сценарии.");
}
}

void testModel()
{
    QTemporaryDir dir;
    require(dir.isValid(), "К12. Не удалось создать папку для испытаний.");
    Store store(dir.path());
    store.create();
    Scenario first{"Библиотека", "Мошенник", 1, "Получение личных данных", "Профили читателей",
                   "Утечка данных", "Двухфакторный вход", true, "Базовые навыки. В профилях есть личные данные."};
    Scenario second = first;
    second.resource = "История выдачи";
    second.measure = "Ограничение доступа";
    second.reason = "Базовые навыки. История связана с читателем.";
    store.append(first);
    store.append(second);
    store.append({"Библиотека", "Конкурент", 2, "Срыв обслуживания", "Каталог", "Простой",
                  "Резервный сервис", true, "Опытная команда. Простой каталога сорвёт выдачу."});
    store.append({"Библиотека", "Мошенник", 1, "Получение выгоды", "Оплата", "Финансовый ущерб",
                  "Подтверждение платежа", false, "Базовые навыки. Онлайн-оплата отключена."});
    store.append({"Архив", "Мошенник", 1, "Получение личных данных", "Заявки", "Утечка данных",
                  "Ограничение доступа", true, "Базовые навыки. В заявках есть личные данные."});
    require(store.select("Архив") == 1, "К12. Ошибка подготовки второго файла.");
    const auto original = contents(dir.filePath("scenarios.bin"));
    const auto selected = contents(dir.filePath("selected.bin"));
    const Model model = buildModel(store, " библиотекА ");
    require(model.total == 3 && model.profiles.size() == 2, "К12. Ошибка отбора сценариев.");
    const Profile& a = model.profiles.at(0);
    const Profile& b = model.profiles.at(1);
    require(a.type == "Мошенник" && a.count == 2 && a.levels == QStringList{"Н1"}
            && a.goals == QStringList{"Получение личных данных"}
            && a.resources == QStringList{"Профили читателей", "История выдачи"}
            && a.consequences == QStringList{"Утечка данных"}
            && a.measures == QStringList{"Двухфакторный вход", "Ограничение доступа"},
            "К12. Неверный профиль мошенника.");
    require(b.type == "Конкурент" && b.count == 1 && b.levels == QStringList{"Н2"}
            && b.goals == QStringList{"Срыв обслуживания"} && b.resources == QStringList{"Каталог"}
            && b.consequences == QStringList{"Простой"} && b.measures == QStringList{"Резервный сервис"},
            "К12. Неверный профиль конкурента.");
    checkWindows(store, second.reason);
    const Model archive = buildModel(store, "Архив");
    require(archive.total == 1 && archive.profiles.size() == 1
            && archive.profiles.first().resources == QStringList{"Заявки"}, "К12. Ошибка модели архива.");
    bool absent = false;
    try {
        buildModel(store, "Школа");
    } catch (const std::runtime_error& error) {
        absent = QString::fromUtf8(error.what()) == "Актуальных сценариев нет.";
    }
    require(absent, "К12. Пропущено сообщение о пустой модели.");
    require(original == contents(dir.filePath("scenarios.bin")) && selected == contents(dir.filePath("selected.bin")),
            "К12. Построение модели изменило данные.");
    second.level = 2;
    second.reason = "Есть опыт работы с такими системами. История связана с читателем.";
    second.type = "МОШЕННИК";
    second.goal = first.goal.toLower();
    store.replace(1, second);
    const Model changed = buildModel(store, "Библиотека");
    require(changed.profiles.size() == 2 && changed.profiles.first().levels == QStringList{"Н1", "Н2"}
            && changed.profiles.first().goals == a.goals, "К12. Ошибка сравнения строк или объединения уровней.");
    checkWindows(store, second.reason);
}
