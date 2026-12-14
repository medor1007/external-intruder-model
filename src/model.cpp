#include "model.h"
#include "scenario.h"
#include "store.h"

#include <QDialog>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <stdexcept>

namespace {
void addUnique(QStringList& values, const QString& value)
{
    const QString key = normalized(value);
    for (const QString& previous : values)
        if (normalized(previous) == key)
            return;
    values.append(value);
}
}

Model buildModel(const Store& store, const QString& object)
{
    const QString key = normalized(checkedText(object, 0));
    Model result;
    store.scan([&](qint64, const Scenario& s) {
        if (!s.relevant || normalized(s.object) != key)
            return;
        if (result.total == 0)
            result.object = s.object;
        ++result.total;
        const QString type = normalized(s.type);
        // Ищем прямо в результате. Новые группы идут в порядке первого появления.
        qsizetype index = 0;
        while (index < result.profiles.size() && normalized(result.profiles.at(index).type) != type)
            ++index;
        if (index == result.profiles.size()) {
            Profile group;
            group.type = s.type;
            result.profiles.append(group);
        }
        Profile& profile = result.profiles[index];
        ++profile.count;
        addUnique(profile.levels, field(s, 2));
        addUnique(profile.goals, s.goal);
        addUnique(profile.resources, s.resource);
        addUnique(profile.consequences, s.consequence);
        addUnique(profile.measures, s.measure);
    });
    if (result.total == 0)
        throw std::runtime_error("Актуальных сценариев нет.");
    return result;
}

namespace {
QString profileHtml(const Profile& profile)
{
    // Пользовательские строки выводятся как текст, даже если в них есть теги.
    QString html = "<h3>" + profile.type.toHtmlEscaped() + "</h3>"
                   "<table width='100%' cellspacing='0' cellpadding='6'>";
    auto row = [&](const QString& title, const QString& text) {
        html += "<tr><td width='34%'><b>" + title + "</b></td><td>"
                + text.toHtmlEscaped() + "</td></tr>";
    };
    row("Категория", "Внешний");
    row("Уровень возможностей", profile.levels.join(", "));
    row("Цель", profile.goals.join(", "));
    row("Ресурсы", profile.resources.join(", "));
    row("Последствие", profile.consequences.join(", "));
    row("Меры защиты", profile.measures.join(", "));
    return html + "</table>";
}

void addCloseButton(QVBoxLayout* layout, QDialog* dialog)
{
    auto* close = new QPushButton("Закрыть");
    close->setMinimumSize(134, 32);
    layout->addWidget(close, 0, Qt::AlignRight);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
}

void showSources(QWidget* parent, const Store& store, const QString& object, const QString& type)
{
    QDialog dialog(parent);
    dialog.setObjectName("sourceDialog");
    dialog.setWindowTitle("Исходные сценарии — " + object + " — " + type);
    dialog.resize(780, 530);
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QPlainTextEdit;
    text->setObjectName("sourceText");
    text->setReadOnly(true);
    layout->addWidget(text);
    addCloseButton(layout, &dialog);

    // При раскрытии группы снова читаем основной файл по одной записи.
    const QString objectKey = normalized(object);
    const QString typeKey = normalized(type);
    int count = 0;
    store.scan([&](qint64, const Scenario& s) {
        if (!s.relevant || normalized(s.object) != objectKey || normalized(s.type) != typeKey)
            return;
        if (count > 0)
            text->appendPlainText("");
        text->appendPlainText(QString("Сценарий %1").arg(++count));
        text->appendPlainText("Объект — " + s.object);
        text->appendPlainText("Тип нарушителя — " + s.type);
        text->appendPlainText(QString("Уровень возможностей — Н%1").arg(s.level));
        text->appendPlainText("Цель — " + s.goal);
        text->appendPlainText("Ресурс — " + s.resource);
        text->appendPlainText("Последствие — " + s.consequence);
        text->appendPlainText("Мера защиты — " + s.measure);
        text->appendPlainText("Актуален — Да");
        text->appendPlainText("Обоснование — " + s.reason);
    });
    if (count == 0)
        throw std::runtime_error("Актуальных сценариев нет.");
    text->moveCursor(QTextCursor::Start);
    dialog.exec();
}
}

void showModel(QWidget* parent, const Store& store, const QString& object)
{
    const Model model = buildModel(store, object);
    QDialog dialog(parent);
    dialog.setObjectName("modelDialog");
    dialog.setWindowTitle("Модель внешнего нарушителя — " + model.object);
    dialog.resize(964, 450);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(15, 15, 15, 15);
    layout->setSpacing(16);
    layout->addWidget(new QLabel(QString("Актуальных сценариев — %1. Типов нарушителей — %2.")
                                 .arg(model.total).arg(model.profiles.size())));
    auto* body = new QHBoxLayout;
    body->setSpacing(13);
    layout->addLayout(body, 1);

    auto* types = new QTreeWidget;
    types->setObjectName("modelTypes");
    types->setRootIsDecorated(false);
    types->setHeaderLabel("Тип нарушителя");
    types->header()->setMinimumHeight(32);
    types->setMinimumWidth(175);
    for (const Profile& profile : model.profiles) {
        const QString itemText = profile.type + QString(" (%1)").arg(profile.count);
        auto* item = new QTreeWidgetItem(types, QStringList{itemText});
        item->setSizeHint(0, QSize(0, 34));
        item->setToolTip(0, Qt::convertFromPlainText(itemText));
    }
    body->addWidget(types, 1);

    auto* panel = new QFrame;
    panel->setFrameShape(QFrame::StyledPanel);
    panel->setBackgroundRole(QPalette::Base);
    panel->setAutoFillBackground(true);
    body->addWidget(panel, 3);
    auto* content = new QVBoxLayout(panel);
    content->setContentsMargins(12, 12, 12, 16);
    auto* summary = new QTextBrowser;
    summary->setObjectName("modelSummary");
    summary->setFrameShape(QFrame::NoFrame);
    content->addWidget(summary, 1);
    auto* sources = new QPushButton("Исходные сценарии…");
    sources->setObjectName("sourceButton");
    sources->setMinimumSize(215, 32);
    content->addWidget(sources, 0, Qt::AlignLeft);
    addCloseButton(layout, &dialog);

    QObject::connect(types, &QTreeWidget::currentItemChanged, &dialog, [=, &model] {
        int index = types->indexOfTopLevelItem(types->currentItem());
        if (index >= 0)
            summary->setHtml(profileHtml(model.profiles.at(index)));
        sources->setEnabled(index >= 0);
    });
    QObject::connect(sources, &QPushButton::clicked, &dialog, [&] {
        int index = types->indexOfTopLevelItem(types->currentItem());
        if (index < 0)
            return;
        try {
            showSources(&dialog, store, model.object, model.profiles.at(index).type);
        } catch (const std::runtime_error& error) {
            QMessageBox::warning(&dialog, "Ошибка чтения", QString::fromUtf8(error.what()));
        }
    });
    types->setCurrentItem(types->topLevelItem(0));
    dialog.exec();
}
