#pragma once
#include "store.h"
class QWidget;

struct ViewOptions {
    QString key, type;
    int relevance = 0;
    int sortColumn = -1;
    bool descending = false;
    bool matches(const Scenario& s) const;
};

bool editScenario(QWidget* parent, Scenario& scenario, bool editing);
bool chooseOptions(QWidget* parent, const Store& store, ViewOptions& options);
