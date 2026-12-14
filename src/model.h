#pragma once

#include <QList>
#include <QStringList>

class Store;
class QWidget;

// Сводка содержит только результаты группировки, без копий исходных записей.
struct Profile {
    QString type;
    int count = 0;
    QStringList levels, goals, resources, consequences, measures;
};

struct Model {
    QString object;
    int total = 0;
    QList<Profile> profiles;
};

Model buildModel(const Store& store, const QString& object);
void showModel(QWidget* parent, const Store& store, const QString& object);
