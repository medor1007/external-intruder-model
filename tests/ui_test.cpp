#include "auth.h"
#include "mainwindow.h"
#include "store.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <exception>
#include <stdexcept>

namespace {
void check(bool ok, const QString& message)
{
    if (!ok)
        throw std::runtime_error(message.toStdString());
}

template<class T>
T* child(QWidget* parent, const QString& name)
{
    T* found = parent->findChild<T*>(name);
    check(found, "Не найден элемент окна " + name);
    return found;
}

void capture(QWidget* widget, const QString& name)
{
    const QString folder = qEnvironmentVariable("MVN_SCREENSHOTS");
    if (folder.isEmpty())
        return;
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QDir dir(folder);
    check(dir.mkpath(".") && widget->grab().save(dir.filePath(name + ".png")),
          "Не удалось записать снимок " + name);
}

// Обработчики запускаются в цикле событий настоящего модального диалога.
// Исключения из теста передаём вызывающей функции после выхода из Qt.
using Inspect = std::function<void(QDialog*)>;

void drive(const std::function<void()>& open, const QString& name = {},
           const Inspect& inspect = {}, bool yes = true)
{
    QTimer prompts;
    QString unexpected;
    QObject::connect(&prompts, &QTimer::timeout, [&] {
        auto box = dynamic_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box)
            return;
        if (box->button(QMessageBox::Yes))
            box->button(yes ? QMessageBox::Yes : QMessageBox::No)->click();
        else {
            if (box->icon() == QMessageBox::Critical)
                unexpected = box->text();
            box->accept();
        }
    });
    prompts.start(5);
    bool visited = false;
    std::exception_ptr failure;
    if (inspect) {
        QTimer::singleShot(0, &prompts, [&] {
            auto dialog = dynamic_cast<QDialog*>(QApplication::activeModalWidget());
            try {
                check(dialog && dialog->objectName() == name,
                      "Ожидалось окно " + name + ", открыто " + (dialog ? dialog->objectName() : "—"));
                visited = true;
                inspect(dialog);
                check(!dialog->isVisible(), "Не закрыто окно " + name);
            } catch (...) {
                failure = std::current_exception();
                if (dialog)
                    dialog->reject();
            }
        });
    }
    open();
    if (failure)
        std::rethrow_exception(failure);
    check(unexpected.isEmpty(), "Ошибка программы. " + unexpected);
    check(!inspect || visited, "Окно не появилось. " + name);
}

void signIn(const QString& dir, bool first)
{
    Access access(dir);
    check(access.needsSetup() == first, "Неверно определён первый запуск.");
    const QString password = "Учебный-" + QDir(dir).dirName();
    bool accepted = false;
    drive([&] { accepted = login(nullptr, access); }, "loginDialog", [&](QDialog* dialog) {
        auto pass = child<QLineEdit>(dialog, "password");
        auto enter = child<QPushButton>(dialog, "enter");
        check(pass->echoMode() == QLineEdit::Password, "Пароль отображается открыто.");
        if (first) {
            capture(dialog, "login");
            auto repeat = child<QLineEdit>(dialog, "repeat");
            pass->setText(password);
            repeat->setText("Несовпадение");
            enter->click();
            check(access.needsSetup() && dialog->isVisible(), "Принято несовпадение паролей.");
            pass->setText(password);
            repeat->setText(password);
            enter->click();
            check(!access.needsSetup() && !repeat->isVisible(), "Пароль не задан.");
            pass->setText("Ошибка");
            enter->click();
            check(dialog->isVisible() && pass->text().isEmpty(), "Принят неверный пароль.");
            capture(dialog, "wrong-password");
        }
        pass->setText(password);
        enter->click();
    });
    check(accepted, "Вход не выполнен.");
}

void fillEditor(QDialog* dialog, const Scenario& s)
{
    for (int i : {0, 1, 3, 4, 5, 6, 8})
        child<QLineEdit>(dialog, "f" + QString::number(i))->setText(field(s, i));
    child<QComboBox>(dialog, "f2")->setCurrentIndex(s.level);
    child<QComboBox>(dialog, "f7")->setCurrentIndex(s.relevant ? 1 : 2);
}

QByteArray contents(const QString& path)
{
    QFile f(path);
    check(f.open(QIODevice::ReadOnly), "Нет файла " + path);
    return f.readAll();
}
} // namespace

void testUi(const QDir& dir, bool reopen)
{
    signIn(dir.path(), !reopen);
    const Scenario sample[] = {
        {"Библиотека", "Мошенник", 1, "Получение личных данных", "Профили читателей",
         "Утечка данных", "Двухфакторный вход", true, "Базовые навыки. В профилях есть личные данные."},
        {"Библиотека", "Мошенник", 1, "Получение личных данных", "История выдачи",
         "Утечка данных", "Ограничение доступа", true, "Базовые навыки. История связана с читателем."},
        {"Библиотека", "Конкурент", 2, "Срыв обслуживания", "Каталог",
         "Простой", "Резервный сервис", true, "Опытная команда. Простой каталога сорвёт выдачу."},
        {"Библиотека", "Мошенник", 1, "Получение выгоды", "Оплата",
         "Финансовый ущерб", "Подтверждение платежа", false, "Базовые навыки. Онлайн-оплата отключена."},
        {"Архив", "Мошенник", 1, "Получение личных данных", "Заявки",
         "Утечка данных", "Ограничение доступа", true, "Базовые навыки. В заявках есть личные данные."}
    };
    if (reopen) {
        MainWindow reopened(dir.path());
        reopened.show();
        drive([&] { child<QAction>(&reopened, "view")->trigger(); });
        check(child<QTableWidget>(&reopened, "scenarios")->rowCount() == 5, "Не восстановлены записи.");
        for (bool selected : {false,true}) {
            int rows=0;
            Store(dir.path()).scan([&](qint64 i,const Scenario& s){
                check(i < (selected ? 3 : 5), "Лишняя запись после перезапуска.");
                for (int c=0;c<9;c++)
                    check(field(s,c)==field(sample[i],c), "После перезапуска изменено поле.");
                ++rows;
            },selected);
            check(rows==(selected ? 3 : 5), "Неверное число записей после перезапуска.");
        }
        reopened.close();
        return;
    }
    MainWindow window(dir.path());
    window.show();
    QApplication::processEvents();
    auto table = child<QTableWidget>(&window, "scenarios");
    auto key = child<QLineEdit>(&window, "objectKey");
    auto status = child<QLabel>(&window, "status");
    auto run = [&](const QString& name, const QString& dialog = {}, const Inspect& inspect = {}, bool yes = true) {
        auto action = child<QAction>(&window, name);
        check(action->isEnabled(), "Недоступна команда " + name);
        drive([&] { action->trigger(); }, dialog, inspect, yes);
        QApplication::processEvents();
    };
    auto verifyRows = [&](const QString& expected) {
        check(table->rowCount() == expected.size(), "Неверное количество строк для " + expected);
        for (int i = 0; i < table->rowCount(); ++i) {
            const auto cell = table->item(i, 4);
            check(cell && cell->text() == sample[expected[i].digitValue()-1].resource,
                  "Неверный порядок строк для " + expected);
        }
    };

    // К03–К05. Создание, пустой просмотр, ввод, изменение, отмена и удаление.
    run("create");
    run("view");
    verifyRows("");
    check(status->text().contains("пуст"), "Нет сообщения о пустом файле.");
    capture(&window, "empty");
    for (int i = 0; i < 5; ++i) {
        run("add", "editor", [&](QDialog* dialog) {
            fillEditor(dialog, sample[i]);
            if (i == 1)
                child<QLineEdit>(dialog, "f4")->setText("История");
            child<QPushButton>(dialog, "submit")->click();
        });
    }
    run("view");
    check(table->rowCount() == 5 && table->item(1, 4) && table->item(1, 4)->text() == "История",
          "Не сохранены введённые строки.");
    const QString path = dir.filePath("scenarios.bin");
    const auto initial = contents(path);
    table->selectRow(1);
    run("edit", "editor", [&](QDialog* dialog) {
        fillEditor(dialog, sample[1]);
        dialog->reject();
    });
    check(contents(path) == initial, "Отмена правки изменила данные.");
    table->selectRow(1);
    run("edit", "editor", [&](QDialog* dialog) {
        fillEditor(dialog, sample[1]);
        child<QLineEdit>(dialog, "f4")->setCursorPosition(0);
        capture(dialog, "edit");
        child<QPushButton>(dialog, "submit")->click();
    });
    run("view");
    verifyRows("12345");
    const auto correct = contents(path);
    table->selectRow(1);
    run("remove", {}, {}, false);
    check(contents(path) == correct, "Отмена удаления изменила данные.");
    run("add", "editor", [&](QDialog* dialog) {
        fillEditor(dialog, sample[0]);
        child<QLineEdit>(dialog, "f4")->setText("Пробная запись");
        child<QPushButton>(dialog, "submit")->click();
    });
    check(table->rowCount() == 6, "Нет пробной записи.");
    table->selectRow(5);
    run("remove");
    verifyRows("12345");
    check(contents(path) == correct, "Удаление затронуло другие записи.");
    run("view");
    table->selectRow(0);
    run("view");
    capture(&window, "main");

    // К06. Нормализация ключа без поиска по подстроке.
    for (const QString text : {" библиотека ", "БИБЛИОТЕКА", "Библиотека №2", "Школа"}) {
        key->setText(text);
        run("find");
        verifyRows(normalized(text) == "библиотека" ? "1234" : "");
        if (table->rowCount() == 0)
            check(status->text().contains("не найдено"), "Нет сообщения об отсутствии совпадений.");
    }
    run("reset");
    verifyRows("12345");

    auto filter = [&](int column, int order, int relevance, bool type = false) {
        run("filter", "filterDialog", [&](QDialog* dialog) {
            child<QComboBox>(dialog, "sortField")->setCurrentIndex(column);
            child<QComboBox>(dialog, "order")->setCurrentIndex(order);
            child<QComboBox>(dialog, "relevance")->setCurrentIndex(relevance);
            auto types = child<QComboBox>(dialog, "type");
            types->setCurrentIndex(type ? types->findText("Мошенник") : 0);
            if (type && relevance == 1)
                capture(dialog, "filter");
            child<QPushButton>(dialog, "apply")->click();
        });
    };
    Store store(dir.path());
    auto verifySelection = [&](const QString& expected) {
        int n = 0;
        store.scan([&](qint64 i, const Scenario& s) {
            check(i < expected.size(), "В выборке есть лишние строки.");
            for (int c = 0; c < 9; ++c)
                check(field(s, c) == field(sample[expected[i].digitValue()-1], c), "Ошибка выборки.");
            ++n;
        }, true);
        check(n == expected.size(), "Неполная выборка.");
        check(contents(path) == correct, "Изменился исходный файл.");
    };

    // К07–К08. Отбор из исходного файла независимо от представления.
    filter(0, 0, 2);
    verifyRows("4");
    key->setText("Библиотека");
    run("saveSelection");
    verifySelection("123");
    run("reset");
    filter(5, 0, 0);
    key->setText("Библиотека");
    run("saveSelection");
    verifySelection("123");
    run("openSelection", "selection", [](QDialog* dialog) {
        const auto result = child<QTableWidget>(dialog, "selectedTable");
        check(result->rowCount() == 3 && result->editTriggers() == QAbstractItemView::NoEditTriggers,
              "Неверное представление сохранённой выборки.");
        capture(dialog, "selected");
        dialog->accept();
    });
    key->setText("Школа");
    run("saveSelection");
    verifySelection("");
    run("openSelection", "selection", [](QDialog* dialog) {
        check(child<QTableWidget>(dialog, "selectedTable")->rowCount() == 0, "Остались старые записи.");
        dialog->accept();
    });
    run("reset");

    // К09. Эталонные порядки из плана испытаний.
    const QString orders[9][2] = {{"51234","12345"}, {"31245","12453"}, {"12453","31245"},
        {"41253","31254"}, {"52341","14325"}, {"31254","41253"}, {"12543","34251"},
        {"41235","12354"}, {"51243","34215"}};
    for (int c = 0; c < 9; ++c) {
        for (int direction : {0, 1}) {
            filter(c + 1, direction, 0);
            verifyRows(orders[c][direction]);
            run("reset");
        }
    }
    filter(0, 0, 1);
    verifyRows("1235");
    run("reset");
    filter(0, 0, 0, true);
    verifyRows("1245");
    run("reset");
    filter(0, 0, 1, true);
    verifyRows("125");
    run("reset");

    // К06. Новый поиск по ключу сбрасывает предыдущие условия.
    filter(0,0,2);
    key->setText("Библиотека");
    run("find");
    verifyRows("1234");
    filter(5,0,0);
    verifyRows("2341");
    run("reset");
    // К10. Отказ при недопустимом поле с последующей отменой.
    window.command("unknown");
    check(status->text().contains("Неизвестная команда"), "Не отклонена неизвестная команда.");
    run("add", "editor", [&](QDialog* dialog) {
        fillEditor(dialog, sample[0]);
        child<QComboBox>(dialog, "f7")->setCurrentIndex(0);
        child<QPushButton>(dialog, "submit")->click();
        check(dialog->isVisible(), "Не выбрана актуальность.");
        fillEditor(dialog, sample[0]);
        child<QLineEdit>(dialog, "f0")->setText("   ");
        child<QPushButton>(dialog, "submit")->click();
        check(dialog->isVisible(), "Пустое поле принято.");
        capture(dialog, "invalid");
        dialog->reject();
    });
    check(contents(path) == correct, "Ошибочный ввод изменил файл.");

    // Последняя строка оборвана. Успешно прочитанная часть не должна остаться в таблице.
    table->selectRow(1);
    check(QFile::resize(path, correct.size() - 3), "Не удалось оборвать последнюю запись.");
    run("view");
    check(table->rowCount() == 0 && table->currentRow() == -1 && table->selectedItems().isEmpty(),
          "При сбое чтения остались строки или выделение.");
    check(status->text().contains("повреждены"), "Нет предупреждения о повреждении файла.");
    capture(&window, "read-error");
    QFile restore(path);
    check(restore.open(QIODevice::WriteOnly) && restore.write(correct) == correct.size() && restore.flush(),
          "Не удалось восстановить контрольную копию.");
    restore.close();
    run("view");
    verifyRows("12345");

    // К12. Выборка содержит архив, а модель строится по библиотеке.
    key->setText("Архив");
    run("saveSelection");
    verifySelection("5");
    key->setText("Библиотека");
    run("model", "modelDialog", [&](QDialog* dialog) {
        auto tree = child<QTreeWidget>(dialog, "modelTypes");
        check(tree->topLevelItemCount() == 2 && tree->topLevelItem(0)->text(0) == "Мошенник (2)"
              && tree->topLevelItem(1)->text(0) == "Конкурент (1)", "Неверный состав модели.");
        const auto text = child<QTextBrowser>(dialog, "modelSummary")->toPlainText();
        check(text.contains("История выдачи") && text.contains("Профили читателей")
              && !text.contains("Оплата"), "Неверные ресурсы в сводке.");
        capture(dialog, "model");
        drive([&] { child<QPushButton>(dialog, "sourceButton")->click(); }, "sourceDialog",
              [&](QDialog* source) {
                  const auto lines = child<QPlainTextEdit>(source, "sourceText")->toPlainText();
                  check(lines.contains(sample[0].reason) && lines.contains(sample[1].reason),
                        "Нет обоснований сценариев.");
                  capture(source, "source");
                  source->accept();
              });
        dialog->accept();
    });
    verifySelection("5");

    // К11. Повторный вход и чтение обоих файлов.
    key->setText("Библиотека");
    run("saveSelection");
    run("exit");
    check(!window.isVisible(), "Команда выхода не закрыла окно.");
    verifySelection("123");
}
