#pragma once
#include <QString>

struct Scenario {
    QString object, type;
    int level = 0;
    QString goal, resource, consequence, measure;
    bool relevant = false;
    QString reason;
};

QString normalized(const QString& text);
QString checkedText(const QString& text, int column);
Scenario validated(Scenario s);
QString field(const Scenario& s, int column);
QString fieldName(int column);
int limit(int column);
bool lessBy(const Scenario& a, const Scenario& b, int column);
