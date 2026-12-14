#include "mainwindow.h"
#include "model.h"
#include <QDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTableWidget>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace {
QTableWidget* makeTable(QVBoxLayout* layout) {
    auto* table = new QTableWidget(0,6);
    table->setHorizontalHeaderLabels({"Объект","Нарушитель","Уровень","Цель","Ресурс","Актуален"});
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(32);
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    table->horizontalHeader()->setMinimumHeight(32);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int widths[] = {144,154,96,255,194,106};
    for (int c=0;c<6;++c) table->setColumnWidth(c,widths[c]);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setWordWrap(false);
    table->setMinimumHeight(154);
    layout->addWidget(table,1);
    auto* details = new QGridLayout;
    details->setHorizontalSpacing(24);
    details->setColumnStretch(1,1);
    for (int column : {5,6,8}) {
        auto* title = new QLabel("<b>" + fieldName(column) + "</b>");
        auto* content = new QLabel;
        content->setWordWrap(true);
        content->setTextFormat(Qt::PlainText);
        content->setTextInteractionFlags(Qt::TextSelectableByMouse);
        const int row = details->rowCount();
        details->addWidget(title,row,0,Qt::AlignTop);
        details->addWidget(content,row,1);
        QObject::connect(table,&QTableWidget::itemSelectionChanged,content,[=]{
            const auto* item = table->item(table->currentRow(),0);
            content->setText(item ? item->data(Qt::UserRole + column).toString() : QString());
        });
    }
    layout->addLayout(details);
    return table;
}

void display(QTableWidget* table, qint64 index, const Scenario& s) {
    const int row = table->rowCount();
    table->insertRow(row);
    for (int c=0;c<6;++c) {
        auto* item = new QTableWidgetItem(field(s,c==5 ? 7 : c));
        item->setToolTip(Qt::convertFromPlainText(item->text()));
        if (c==2 || c==5) item->setTextAlignment(Qt::AlignCenter);
        table->setItem(row,c,item);
    }
    auto* first = table->item(row,0);
    first->setData(Qt::UserRole,index);
    for (int c : {5,6,8}) first->setData(Qt::UserRole+c,field(s,c));
}

// Панель подробностей и сортировка используют только уже выведенные ячейки.
Scenario visibleScenario(QTableWidget* table, int row) {
    auto cell = [&](int c){ return table->item(row,c)->text(); };
    auto extra = [&](int c){ return table->item(row,0)->data(Qt::UserRole+c).toString(); };
    return {cell(0),cell(1),cell(2).mid(1).toInt(),cell(3),cell(4),extra(5),extra(6),
            cell(5)=="Да",extra(8)};
}

void sortView(QTableWidget* table, const ViewOptions& options) {
    using Numbered = std::pair<qint64,Scenario>;
    std::vector<Numbered> rows;
    for (int r=0; r<table->rowCount(); ++r)
        rows.emplace_back(table->item(r,0)->data(Qt::UserRole).toLongLong(),visibleScenario(table,r));
    std::stable_sort(rows.begin(),rows.end(),[&](const Numbered& a, const Numbered& b) {
        return options.descending ? lessBy(b.second,a.second,options.sortColumn)
                                  : lessBy(a.second,b.second,options.sortColumn);
    });
    table->setRowCount(0);
    for (const auto& entry : rows) display(table,entry.first,entry.second);
}

bool ask(QWidget* parent, const QString& text) {
    return QMessageBox::question(parent,"Подтверждение",text,
              QMessageBox::Yes|QMessageBox::No,QMessageBox::No) == QMessageBox::Yes;
}
}

MainWindow::MainWindow(const QString& dir) : store(dir) {
    setWindowTitle("Модель внешнего нарушителя");
    resize(1010,530);
    auto* central = new QWidget;
    setCentralWidget(central);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(15,13,15,8);
    layout->setSpacing(13);
    auto* top = new QHBoxLayout;
    auto* bottom = new QHBoxLayout;
    layout->addLayout(top);
    top->addWidget(new QLabel("Объект"));
    key = new QLineEdit;
    key->setObjectName("objectKey");
    key->setMaxLength(1000);
    key->setPlaceholderText("Полное название, 1–100 знаков");
    key->setToolTip("Полное совпадение без учёта регистра и пробелов по краям.");
    key->setMinimumWidth(270);
    top->addWidget(key);
    connect(key,&QLineEdit::returnPressed,this,[this]{command("find");});
    table = makeTable(layout);
    table->setObjectName("scenarios");
    connect(table,&QTableWidget::cellDoubleClicked,this,[this]{command("edit");});
    layout->addLayout(bottom);
    message = new QLabel;
    message->setObjectName("status");
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    total = new QLabel;
    statusBar()->addWidget(message,1);
    statusBar()->addPermanentWidget(total);
    statusBar()->addPermanentWidget(new QLabel("    scenarios.bin  "));
    auto* file = menuBar()->addMenu("Файл");
    auto* edit = menuBar()->addMenu("Правка");
    auto* select = menuBar()->addMenu("Выборка");
    auto* help = menuBar()->addMenu("Справка");
    auto action = [this](QMenu* menu, const QString& id, const QString& text, QHBoxLayout* bar=nullptr) {
        auto* a = menu->addAction(text);
        a->setObjectName(id);
        connect(a,&QAction::triggered,this,[this,id]{command(id);});
        if (bar) {
            auto* button = new QPushButton(text);
            button->setObjectName(id+"Button");
            bar->addWidget(button);
            connect(button,&QPushButton::clicked,a,&QAction::trigger);
        }
    };
    action(file,"create","Создать файл");
    action(file,"view","Просмотреть");
    action(file,"openSelection","Открыть выборку…");
    file->addSeparator();
    action(file,"exit","Выход");
    action(edit,"add","Добавить…",bottom);
    action(edit,"edit","Изменить…",bottom);
    action(edit,"remove","Удалить…",bottom);
    bottom->addStretch();
    action(select,"find","Найти",top);
    top->addStretch();
    action(select,"filter","Сортировка и фильтры…",top);
    action(select,"reset","Сбросить",top);
    select->addSeparator();
    action(select,"saveSelection","Сохранить актуальные…",bottom);
    action(select,"model","Построить модель",bottom);
    action(help,"help","Как работать");
    if (store.exists()) command("view");
    else status("Начните с команды «Файл» → «Создать файл».");
}

void MainWindow::status(const QString& text, bool error) {
    message->setStyleSheet(error ? "color:#b53028" : "");
    message->setText(text);
}

void MainWindow::refresh(qint64 focus) {
    table->setRowCount(0);
    total->clear();
    int count=0, row=0;
    try {
        // Обрабатываем ключ в одном проходе, не накапливая записи.
        store.scan([&](qint64 i, const Scenario& s){
            ++count;
            if (options.matches(s)) display(table,i,s);
        });
        if (options.sortColumn >= 0) sortView(table,options);
        if (focus>=0) {
            for (int r=0;r<table->rowCount();++r)
                if (table->item(r,0)->data(Qt::UserRole).toLongLong()==focus) row=r;
        }
    } catch (...) {
        table->setRowCount(0);
        throw;
    }
    int visible = table->rowCount();
    if (visible) table->setCurrentCell(row,0);
    total->setText(QString("Показано %1 из %2").arg(visible).arg(count));
    if (!count) status("Исходный файл пуст. Добавьте первый сценарий.");
    else if (!visible) status("Записей не найдено. Измените условия или нажмите «Сбросить».");
    else if (!options.key.isEmpty()) status("Объект поиска — " + options.key);
    else status(options.sortColumn>=0 ? "Сортировка по полю «"+fieldName(options.sortColumn)+"»." : "Данные прочитаны.");
}

void MainWindow::modify(const QString& operation) {
    if (!store.exists()) throw std::runtime_error("Сначала создайте исходный файл через меню «Файл».");
    const bool adding = operation=="add";
    qint64 index=-1;
    Scenario current;
    if (!adding) {
        auto* first=table->item(table->currentRow(),0);
        if (!first) throw std::runtime_error("Выберите запись в таблице.");
        index=first->data(Qt::UserRole).toLongLong();
        bool found=false;
        store.scan([&](qint64 i,const Scenario& s){
            if (i!=index) return;
            // После внешнего изменения нельзя применять правку к другой строке.
            const Scenario shown=visibleScenario(table,table->currentRow());
            for (int c=0;c<9;c++)
                if (field(s,c)!=field(shown,c)) throw std::runtime_error("Данные изменились. Откройте файл заново.");
            current=s;
            found=true;
        });
        if (!found) throw std::runtime_error("Запись не найдена. Повторите просмотр.");
    }
    if (operation=="remove") {
        if (!ask(this,"Удалить выбранный сценарий?")) return status("Удаление отменено. Данные не изменены.");
        store.remove(index);
        refresh();
        return status("Запись удалена.");
    }
    if (!editScenario(this,current,!adding)) return status("Операция отменена. Данные не изменены.");
    if (adding) store.append(current); else store.replace(index,current);
    refresh(index);
    status(adding ? "Запись добавлена." : "Изменения сохранены.");
}

void MainWindow::selection() {
    QDialog dialog(this);
    dialog.setObjectName("selection");
    dialog.setWindowTitle("Выборка — Модель внешнего нарушителя");
    dialog.resize(1010,445);
    auto* layout = new QVBoxLayout(&dialog);
    auto* label = new QLabel;
    layout->addWidget(label);
    auto* result = makeTable(layout);
    result->setObjectName("selectedTable");
    store.scan([&](qint64 i,const Scenario& s){display(result,i,s);},true);
    int count = result->rowCount();
    if (count) result->setCurrentCell(0,0);
    label->setText((count ? QString("Записей в выборке — %1. ").arg(count) : "Выборка пуста. ")
                   + "Снимок на момент сохранения. Только чтение.");
    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    auto* details = new QPushButton("Подробности…");
    details->setEnabled(count>0);
    buttons->addWidget(details);
    buttons->addStretch();
    auto* close = new QPushButton("Закрыть");
    buttons->addWidget(close);
    connect(details,&QPushButton::clicked,&dialog,[&]{
        if (result->currentRow()<0) return;
        const Scenario s=visibleScenario(result,result->currentRow());
        QStringList lines;
        for (int c=0;c<9;++c) lines << fieldName(c)+" — "+field(s,c);
        QMessageBox info(&dialog);
        info.setWindowTitle("Подробности");
        info.setTextFormat(Qt::PlainText);
        info.setText(lines.join("\n"));
        info.exec();
    });
    connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    dialog.exec();
}

void MainWindow::command(const QString& name) {
    try {
        if (name=="exit") { close(); return; }
        if (name=="create") {
            store.create();
            options={};
            key->clear();
            refresh();
            status("Файл создан. Добавьте первый сценарий.");
        } else if (name=="reset" || name=="view") {
            options={};
            key->clear();
            refresh();
        } else if (name=="find") {
            const auto object=checkedText(key->text(),0);
            options={};
            options.key=object;
            refresh();
        } else if (name=="filter") {
            ViewOptions next=options;
            next.key=key->text();
            if (chooseOptions(this,store,next)) {
                options=next;
                key->setText(options.key);
                refresh();
            }
        } else if (name=="add" || name=="edit" || name=="remove") modify(name);
        else if (name=="saveSelection") {
            const QString object=checkedText(key->text(),0);
            if (store.exists(true) && !ask(this,"Заменить ранее сохранённую выборку?"))
                return status("Сохранение отменено.");
            int count=store.select(object);
            status(count ? QString("Файл selected.bin сформирован. Записей в выборке — %1.").arg(count)
                         : "Актуальных записей нет. Сохранена пустая выборка.");
        } else if (name=="openSelection") selection();
        else if (name=="model") showModel(this,store,checkedText(key->text(),0));
        else if (name=="help") {
            QMessageBox::information(this,"Как работать",
                "Создайте файл через меню «Файл». Добавьте по одному сценарию для каждого сочетания цели, ресурса и последствия.\n\n"
                "Введите название объекта. Команда «Найти» показывает совпадения без учёта регистра. "
                "«Построить модель» группирует актуальные сценарии объекта по типу нарушителя.\n\n"
                "Сохранённая выборка доступна через меню «Файл». Модель и выборка читают весь исходный файл независимо от фильтров.");
        } else throw std::runtime_error("Неизвестная команда. Выберите действие в меню.");
    } catch (const std::exception& e) { status(QString::fromUtf8(e.what()),true); }
}
