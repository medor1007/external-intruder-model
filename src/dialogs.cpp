#include "dialogs.h"
#include <QComboBox>
#include <QDialog>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <stdexcept>

namespace {
auto* combo(const QString& name, const QStringList& items, int current = 0) {
    auto* box = new QComboBox;
    box->setObjectName(name);
    box->addItems(items);
    box->setCurrentIndex(current);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    return box;
}

class Form : public QDialog {
public:
    QGridLayout* grid;
    QLabel* error;
    QHBoxLayout* buttons;
    explicit Form(QWidget* parent, const QString& name, const QString& title) : QDialog(parent) {
        setObjectName(name);
        setWindowTitle(title + " — Модель внешнего нарушителя");
        resize(900, 410);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(18,16,18,16);
        grid = new QGridLayout;
        grid->setHorizontalSpacing(18);
        grid->setVerticalSpacing(7);
        grid->setColumnStretch(0,1);
        grid->setColumnStretch(1,1);
        layout->addLayout(grid, 1);
        error = new QLabel;
        error->setStyleSheet("color:#b53028");
        error->setWordWrap(true);
        error->setMinimumHeight(26);
        layout->addWidget(error);
        buttons = new QHBoxLayout;
        layout->addLayout(buttons);
    }
    void addField(int row, int column, const QString& label, QWidget* input, int span=1) {
        grid->addWidget(new QLabel(label), row*2, column, 1, span, Qt::AlignBottom);
        grid->addWidget(input, row*2+1, column, 1, span);
    }
    QPushButton* finish(const QString& text, const QString& id) {
        buttons->addStretch();
        auto* ok = new QPushButton(text);
        ok->setObjectName(id);
        ok->setDefault(true);
        buttons->addWidget(ok);
        auto* cancel = new QPushButton("Отмена");
        cancel->setObjectName("cancel");
        buttons->addWidget(cancel);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        return ok;
    }
};
}

bool editScenario(QWidget* parent, Scenario& s, bool editing) {
    Form form(parent, "editor", editing ? "Изменить сценарий" : "Добавить сценарий");
    form.resize(924, 465);
    QLineEdit* edits[9] = {};
    auto input = [&](int c, int row, int col, const QString& caption) {
        auto* edit = new QLineEdit(field(s,c));
        edit->setObjectName("f" + QString::number(c));
        form.addField(row, col, caption + QString(" (1–%1)").arg(limit(c)), edit, c == 8 ? 2 : 1);
        edits[c] = edit;
    };
    input(0,0,0,"Объект");
    input(1,0,1,"Тип внешнего нарушителя");
    input(3,1,0,"Цель");
    input(4,1,1,"Ресурс");
    input(5,2,0,"Возможное последствие");
    input(6,2,1,"Мера защиты");
    auto* level = combo("f2", {"Выберите уровень","Н1 — базовый","Н2 — базовый повышенный",
                                 "Н3 — средний","Н4 — высокий"}, s.level);
    auto* relevant = combo("f7", {"Выберите значение","Да","Нет"}, editing ? (s.relevant ? 1 : 2) : 0);
    form.addField(3,0,"Уровень возможностей",level);
    form.addField(3,1,"Актуальность",relevant);
    input(8,4,0,"Обоснование уровня и актуальности");
    auto* submit = form.finish("Сохранить","submit");
    QObject::connect(submit,&QPushButton::clicked,&form,[&] {
        try {
            Scenario result = validated({edits[0]->text(),edits[1]->text(),level->currentIndex(),
                edits[3]->text(),edits[4]->text(),edits[5]->text(),edits[6]->text(),
                relevant->currentIndex()==1,edits[8]->text()});
            if (!relevant->currentIndex()) throw std::runtime_error("Выберите актуальность сценария.");
            if (editing && QMessageBox::question(&form,"Изменение","Сохранить изменения выбранной записи?",
                QMessageBox::Yes | QMessageBox::No,QMessageBox::No) != QMessageBox::Yes) return;
            s = result;
            form.accept();
        } catch (const std::exception& e) { form.error->setText(QString::fromUtf8(e.what())); }
    });
    return form.exec() == QDialog::Accepted;
}

bool ViewOptions::matches(const Scenario& s) const {
    return (key.isEmpty() || normalized(s.object) == normalized(key))
        && (type.isEmpty() || normalized(s.type) == normalized(type))
        && (relevance == 0 || s.relevant == (relevance == 1));
}

bool chooseOptions(QWidget* parent, const Store& store, ViewOptions& opt) {
    Form form(parent,"filterDialog","Сортировка и фильтры");
    form.resize(790,370);
    auto* key = new QLineEdit(opt.key);
    key->setObjectName("filterKey");
    form.addField(0,0,"Объект (1–100 знаков, пустое поле — все объекты)",key,2);
    auto* sort = combo("sortField",{"В порядке файла"});
    for (int c=0;c<9;c++) sort->addItem(fieldName(c));
    sort->setCurrentIndex(opt.sortColumn+1);
    auto* order = combo("order",{"По возрастанию","По убыванию"},opt.descending);
    auto* relevant = combo("relevance",{"Все","Да","Нет"},opt.relevance);
    auto* type = combo("type",{"Все"});
    store.scan([&](qint64, const Scenario& s) {
        if (type->findData(normalized(s.type)) == -1) type->addItem(s.type, normalized(s.type));
    });
    if (!opt.type.isEmpty()) type->setCurrentIndex(qMax(0,type->findData(normalized(opt.type))));
    form.addField(1,0,"Поле сортировки",sort);
    form.addField(1,1,"Направление",order);
    form.addField(2,0,"Актуальность",relevant);
    form.addField(2,1,"Тип нарушителя",type);
    form.grid->addWidget(new QLabel("Порядок записей в файле не изменится."),6,0,1,2);
    auto* reset = new QPushButton("Сбросить");
    form.buttons->addWidget(reset);
    QObject::connect(reset,&QPushButton::clicked,&form,[&]{
        key->clear();
        for (auto* box : {sort,order,relevant,type}) box->setCurrentIndex(0);
    });
    auto* apply = form.finish("Применить","apply");
    QObject::connect(apply,&QPushButton::clicked,&form,[&]{
        try {
            opt.key = key->text().isEmpty() ? QString() : checkedText(key->text(),0);
            opt.sortColumn = sort->currentIndex()-1;
            opt.descending = order->currentIndex()==1;
            opt.relevance = relevant->currentIndex();
            opt.type = type->currentIndex() > 0 ? type->currentText() : QString();
            form.accept();
        } catch (const std::exception& e) { form.error->setText(QString::fromUtf8(e.what())); }
    });
    return form.exec() == QDialog::Accepted;
}
