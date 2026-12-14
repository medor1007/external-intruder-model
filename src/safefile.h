#pragma once
#include <QFile>
#include <QTemporaryDir>

// Временный каталог расположен на том же разделе, что и конечный файл.
// Деструктор QTemporaryDir удаляет незавершённую запись при исключении.
class SafeFile {
public:
    explicit SafeFile(const QString& path);
    QFile& stream() { return file; }
    void commit(bool createOnly);
private:
    QString destination;
    QTemporaryDir temporary;
    QFile file;
};
