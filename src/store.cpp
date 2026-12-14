#include "store.h"

#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QStringDecoder>
#include <QTemporaryFile>
#include <cstdio>
#include <fcntl.h>
#include <limits>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr quint8 version = 1;
constexpr int countOffset = 5; // Четыре байта сигнатуры и байт версии.
constexpr quint32 maxCount = std::numeric_limits<int>::max();
constexpr quint32 maxTextBytes = 300 * 4; // Наибольшее поле, до 4 байт UTF-8 на символ.

[[noreturn]] void error(const QString& message)
{
    throw std::runtime_error(message.toStdString());
}

void checkFormat(bool ok)
{
    if (!ok)
        error("Не удалось прочитать файл. Данные повреждены или формат не поддерживается.");
}

const char* signature(bool selected)
{
    return selected ? "MVNF" : "MVNS";
}

// Буфер ограничен одним полем. Длину из файла проверяем до выделения памяти.
QString readText(QDataStream& in, qint64 end)
{
    quint32 length = 0;
    in >> length;
    checkFormat(length > 0 && length <= maxTextBytes && in.device()->pos() + length <= end);
    const QByteArray bytes = in.device()->read(length);
    // У поля нет служебной метки BOM. Сохраняем даже начальный U+FEFF.
    QStringDecoder decoder(QStringDecoder::Utf8,
                           QStringDecoder::Flag::Stateless | QStringDecoder::Flag::ConvertInitialBom);
    const QString text = decoder(bytes);
    checkFormat(bytes.size() == length && !decoder.hasError());
    return text;
}

Scenario readRecord(QDataStream& in)
{
    quint32 size = 0;
    in >> size;
    // Семь строк со своими длинами и два однобайтовых признака.
    checkFormat(size >= 7 * (4 + 1) + 2 && size <= 7 * (4 + maxTextBytes) + 2);
    const qint64 end = in.device()->pos() + size;
    Scenario s;
    s.object = readText(in, end);
    s.type = readText(in, end);
    quint8 level = 0, relevant = 0;
    in >> level;
    s.level = level;
    s.goal = readText(in, end);
    s.resource = readText(in, end);
    s.consequence = readText(in, end);
    s.measure = readText(in, end);
    in >> relevant;
    checkFormat(relevant <= 1);
    s.relevant = relevant == 1;
    s.reason = readText(in, end);
    checkFormat(in.status() == QDataStream::Ok && in.device()->pos() == end);
    try {
        return validated(s);
    } catch (const std::exception& e) {
        error("Некорректная запись в файле. " + QString::fromUtf8(e.what()));
    }
}

// При отмене или исключении временный файл удаляет QTemporaryFile.
class Writer {
    QTemporaryFile file;
    QDataStream out;
    quint32 count = 0;
    QString destination;

public:
    Writer(const QString& path, bool selected) :
        file(path + ".XXXXXX"), out(&file), destination(path)
    {
        const QFileInfo target(path);
        if (target.exists() && !target.isWritable())
            error("Не удалось сохранить данные. Нет прав на запись в файл.");
        if (!file.open())
            error("Не удалось создать временный файл. Проверьте права на запись и место на диске.");
        out.setByteOrder(QDataStream::LittleEndian);
        out.writeRawData(signature(selected), 4);
        out << version << count;
    }

    void add(const Scenario& s)
    {
        if (count == maxCount)
            error("Слишком много записей в файле.");
        // Для QByteArray в Qt 6.4 длина в байтах предшествует данным.
        const qint64 start = file.pos();
        out << quint32(0) << s.object.toUtf8() << s.type.toUtf8() << quint8(s.level)
            << s.goal.toUtf8() << s.resource.toUtf8() << s.consequence.toUtf8()
            << s.measure.toUtf8() << quint8(s.relevant) << s.reason.toUtf8();
        const qint64 end = file.pos();
        if (out.status() != QDataStream::Ok || !file.seek(start))
            error("Не удалось записать сценарий во временный файл.");
        out << quint32(end - start - 4);
        if (!file.seek(end))
            error("Не удалось завершить запись сценария.");
        ++count;
    }

    void commit(bool createOnly = false)
    {
        if (!file.seek(countOffset))
            error("Не удалось записать заголовок файла.");
        out << count;
        const QByteArray source = QFile::encodeName(file.fileName());
        const QByteArray target = QFile::encodeName(destination);
        if (out.status() != QDataStream::Ok || !file.flush() || ::fsync(file.handle()) != 0)
            error("Ошибка записи. Изменения не сохранены.");
        // link при создании не перезапишет уже существующий файл.
        // Для изменения rename в том же каталоге атомарно заменяет старую версию.
        if (createOnly) {
            if (::link(source.constData(), target.constData()) != 0)
                error("Не удалось создать файл. Проверьте его наличие и права на запись.");
        } else {
            if (::rename(source.constData(), target.constData()) != 0)
                error("Не удалось заменить файл. Изменения не сохранены.");
            file.setAutoRemove(false);
        }
    }
};
} // namespace

Store::Store(QString dir) : directory(QDir(dir).absolutePath()) {}

QString Store::path(bool selected) const
{
    const QString name = QDir(directory).filePath(selected ? "selected.bin" : "scenarios.bin");
    const QFileInfo info(name);
    if (QFileInfo(directory).isSymLink() || info.isSymLink())
        error("Символическая ссылка вместо файла или каталога данных недопустима.");
    if (info.exists() && !info.isFile())
        error("По пути к данным обнаружен не обычный файл.");
    return name;
}

bool Store::exists(bool selected) const
{
    return QFileInfo::exists(path(selected));
}

void Store::scan(const std::function<void(qint64, const Scenario&)>& visit, bool selected) const
{
    const QString name = path(selected);
    if (!QFileInfo::exists(name))
        error(selected ? "Файл выборки не найден. Сначала сформируйте выборку."
                       : "Исходный файл не найден. Сначала создайте файл.");
    QFile file;
    const int fd = ::open(QFile::encodeName(name).constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        error("Не удалось открыть файл для чтения. Проверьте права доступа.");
    struct stat status {};
    if (::fstat(fd, &status) != 0 || !S_ISREG(status.st_mode)
        || !file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        error("Не удалось открыть обычный файл данных.");
    }
    QDataStream in(&file);
    in.setByteOrder(QDataStream::LittleEndian);
    checkFormat(file.read(4) == signature(selected));
    quint8 format = 0;
    quint32 count = 0;
    in >> format >> count;
    checkFormat(in.status() == QDataStream::Ok && format == version && count <= maxCount);
    QString key;
    for (quint32 i = 0; i < count; ++i) {
        const Scenario s = readRecord(in);
        if (selected) {
            if (i == 0)
                key = normalized(s.object);
            checkFormat(s.relevant && normalized(s.object) == key);
        }
        visit(i, s);
    }
    checkFormat(file.pos() == file.size() && file.error() == QFile::NoError);
}

void Store::create()
{
    if (exists())
        error("Исходный файл уже существует. Откройте его для просмотра.");
    Writer(path(false), false).commit(true);
}

void Store::append(const Scenario& scenario)
{
    const Scenario s = validated(scenario);
    Writer output(path(false), false);
    scan([&](qint64, const Scenario& old) { output.add(old); });
    output.add(s);
    output.commit();
}

void Store::change(qint64 index, const Scenario* replacement)
{
    bool found = false;
    Writer output(path(false), false);
    scan([&](qint64 i, const Scenario& old) {
        if (i != index) {
            output.add(old);
        } else {
            found = true;
            if (replacement)
                output.add(*replacement);
        }
    });
    if (!found)
        error("Запись не найдена. Повторите просмотр и выберите строку.");
    output.commit();
}

void Store::replace(qint64 index, const Scenario& scenario)
{
    const Scenario s = validated(scenario);
    change(index, &s);
}

void Store::remove(qint64 index)
{
    change(index, nullptr);
}

int Store::select(const QString& object)
{
    const QString key = normalized(checkedText(object, 0));
    int count = 0;
    Writer output(path(true), true);
    scan([&](qint64, const Scenario& s) {
        if (s.relevant && normalized(s.object) == key) {
            output.add(s);
            ++count;
        }
    });
    output.commit();
    return count;
}
