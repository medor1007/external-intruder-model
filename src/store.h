#pragma once

#include "scenario.h"
#include <functional>

class Store {
public:
    explicit Store(QString dir);

    bool exists(bool selected = false) const;
    void create();
    void append(const Scenario& scenario);
    void replace(qint64 index, const Scenario& scenario);
    void remove(qint64 index);

    // Индекс отсчитывается от нуля в файле, а не в отсортированной таблице.
    void scan(const std::function<void(qint64, const Scenario&)>& visit,
              bool selected = false) const;
    int select(const QString& object);

private:
    QString directory;
    QString path(bool selected) const;
    void change(qint64 index, const Scenario* replacement);
};
