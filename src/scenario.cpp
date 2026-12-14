#include "scenario.h"
#include <QList>
#include <stdexcept>

QString normalized(const QString& text) {
    return text.trimmed().toCaseFolded();
}

QString fieldName(int column) {
    static const QString names[] = {"Объект", "Нарушитель", "Уровень", "Цель", "Ресурс",
                                    "Возможное последствие", "Мера защиты", "Актуален", "Обоснование"};
    if (column < 0 || column > 8) throw std::invalid_argument("Неизвестное поле.");
    return names[column];
}

int limit(int column) {
    static constexpr int lengths[] = {100, 80, 0, 150, 100, 200, 200, 0, 300};
    if (column < 0 || column > 8) throw std::invalid_argument("Неизвестное поле.");
    return lengths[column];
}

QString checkedText(const QString& text, int column) {
    const QString name = fieldName(column);
    const QString value = text.trimmed();
    if (value.isEmpty())
        throw std::runtime_error(QString("Заполните поле «%1».").arg(name).toStdString());
    for (QChar c : text) {
        if (c.category() == QChar::Other_Control || c.category() == QChar::Separator_Line ||
            c.category() == QChar::Separator_Paragraph)
            throw std::runtime_error(QString("Поле «%1» должно занимать одну строку без управляющих символов.").arg(name).toStdString());
    }
    if (!text.isValidUtf16() || value.toUcs4().size() > limit(column))
        throw std::runtime_error(QString("Проверьте поле «%1». Допустимо до %2 символов.")
                                     .arg(name).arg(limit(column)).toStdString());
    return value;
}

Scenario validated(Scenario s) {
    s.object = checkedText(s.object, 0);
    s.type = checkedText(s.type, 1);
    if (s.level < 1 || s.level > 4) throw std::runtime_error("Выберите уровень возможностей от Н1 до Н4.");
    s.goal = checkedText(s.goal, 3);
    s.resource = checkedText(s.resource, 4);
    s.consequence = checkedText(s.consequence, 5);
    s.measure = checkedText(s.measure, 6);
    s.reason = checkedText(s.reason, 8);
    return s;
}

QString field(const Scenario& s, int column) {
    switch (column) {
    case 0: return s.object;
    case 1: return s.type;
    case 2: return "Н" + QString::number(s.level);
    case 3: return s.goal;
    case 4: return s.resource;
    case 5: return s.consequence;
    case 6: return s.measure;
    case 7: return s.relevant ? "Да" : "Нет";
    case 8: return s.reason;
    default: throw std::invalid_argument("Неизвестное поле.");
    }
}

bool lessBy(const Scenario& a, const Scenario& b, int column) {
    if (column == 7) return a.relevant < b.relevant;
    if (column == 2) return a.level < b.level;
    return normalized(field(a, column)) < normalized(field(b, column));
}
