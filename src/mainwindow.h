#pragma once
#include "dialogs.h"
#include <QMainWindow>
class QLineEdit;
class QTableWidget;
class QLabel;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(const QString& dir);
    void command(const QString& name);
private:
    Store store;
    ViewOptions options;
    QLineEdit* key;
    QTableWidget* table;
    QLabel* message;
    QLabel* total;
    void refresh(qint64 focus = -1);
    void modify(const QString& operation);
    void selection();
    void status(const QString& text, bool error = false);
};
