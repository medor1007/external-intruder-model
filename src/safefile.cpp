#include "safefile.h"
#include <QFileInfo>
#include <cstdio>
#include <stdexcept>
#include <unistd.h>

SafeFile::SafeFile(const QString& path)
    : destination(path), temporary(path + ".tmp-XXXXXX"), file(temporary.filePath("new")) {
    const QFileInfo target(path);
    if (target.isSymLink() || (target.exists() && (!target.isFile() || !target.isWritable())))
        throw std::runtime_error("Не удалось сохранить данные. Проверьте путь и права на запись.");
    if (!temporary.isValid() || !file.open(QIODevice::ReadWrite | QIODevice::NewOnly,
                                             QFile::ReadOwner | QFile::WriteOwner))
        throw std::runtime_error("Не удалось создать временный файл. Проверьте права на запись и место на диске.");
}

void SafeFile::commit(bool createOnly) {
    if (!file.flush() || ::fsync(file.handle()) != 0)
        throw std::runtime_error("Ошибка записи. Изменения не сохранены.");
    const auto source = QFile::encodeName(file.fileName());
    const auto target = QFile::encodeName(destination);
    file.close();
    if (file.error()!=QFile::NoError)
        throw std::runtime_error("Не удалось завершить запись файла.");
    // При создании link отказывает, если на месте назначения уже есть файл.
    // При изменении rename атомарно заменяет старую версию новой.
    if (createOnly) {
        if (::link(source.constData(), target.constData()) != 0)
            throw std::runtime_error("Не удалось создать файл. Проверьте его наличие и права на запись.");
    } else if (::rename(source.constData(), target.constData()) != 0) {
        throw std::runtime_error("Не удалось заменить файл. Изменения не сохранены.");
    }
}
