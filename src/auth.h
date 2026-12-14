#pragma once
#include <QString>
class QWidget;

class Access {
public:
    explicit Access(const QString& dir);
    bool needsSetup() const;
    void setup(const QString& password);
    bool verify(const QString& password) const;
private:
    QString path;
};

bool login(QWidget* parent, Access& access);
