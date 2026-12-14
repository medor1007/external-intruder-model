#include "auth.h"
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QtEndian>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>
#include <unistd.h>

namespace {
constexpr quint32 rounds = 600000;
constexpr int saltSize = 16;
constexpr int hashSize = 32;

QByteArray header() {
    QByteArray bytes("MVNA\x01\x01", 6); // версия и номер алгоритма
    const auto count = qToLittleEndian(rounds);
    bytes.append(reinterpret_cast<const char*>(&count), sizeof count);
    return bytes;
}

QByteArray derive(const QString& password, const QByteArray& salt) {
    if (password.trimmed().isEmpty() || password.size() > 256)
        throw std::runtime_error("Введите непустой пароль длиной до 256 знаков.");
    auto input = password.toUtf8();
    QByteArray hash(hashSize, 0);
    const int ok = PKCS5_PBKDF2_HMAC(input.constData(), input.size(),
        reinterpret_cast<const unsigned char*>(salt.constData()), salt.size(),
        rounds, EVP_sha256(), hash.size(), reinterpret_cast<unsigned char*>(hash.data()));
    OPENSSL_cleanse(input.data(), input.size());
    if (ok != 1) throw std::runtime_error("Не удалось проверить пароль.");
    return hash;
}
}

Access::Access(const QString& dir) : path(QDir(dir).filePath("credentials.bin")) {}

bool Access::needsSetup() const {
    QFileInfo file(path);
    if (file.isSymLink() || (file.exists() && !file.isFile()))
        throw std::runtime_error("Недопустимый файл учётных данных.");
    if (file.exists()) return false;
    QDir dir = file.dir();
    for (const auto& name : {"scenarios.bin", "selected.bin"}) {
        QFileInfo data(dir.filePath(name));
        if (data.exists() || data.isSymLink())
            throw std::runtime_error("Файл учётных данных отсутствует. Восстановите комплект из резервной копии.");
    }
    return true;
}

void Access::setup(const QString& password) {
    if (!needsSetup()) throw std::runtime_error("Пароль уже установлен.");
    QByteArray salt(saltSize, 0);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), salt.size()) != 1)
        throw std::runtime_error("Не удалось подготовить учётные данные.");
    const auto bytes = header() + salt + derive(password, salt);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(bytes) != bytes.size() || !file.flush() ||
        ::fsync(file.handle()) != 0 || !file.commit())
        throw std::runtime_error("Не удалось сохранить учётные данные. Проверьте права на запись.");
}

bool Access::verify(const QString& password) const {
    if (needsSetup()) throw std::runtime_error("Пароль ещё не установлен.");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error("Нет доступа к файлу учётных данных.");
    const auto prefix = header();
    const auto size = prefix.size() + saltSize + hashSize;
    const QByteArray bytes = file.read(size + 1);
    if (bytes.size() != size || !bytes.startsWith(prefix) || file.error() != QFile::NoError)
        throw std::runtime_error("Повреждён файл учётных данных. Восстановите его из резервной копии.");
    const auto hash = derive(password, bytes.mid(prefix.size(), saltSize));
    return CRYPTO_memcmp(hash.constData(), bytes.constData() + size - hashSize, hashSize) == 0;
}

bool login(QWidget* parent, Access& access) {
    bool first = access.needsSetup();
    QDialog dialog(parent);
    dialog.setObjectName("loginDialog");
    dialog.setWindowTitle("Модель внешнего нарушителя");
    dialog.setMinimumWidth(420);
    auto layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(22,20,22,18);
    layout->setSpacing(10);
    auto title = new QLabel;
    auto password = new QLineEdit;
    auto confirm = new QLineEdit;
    password->setObjectName("password");
    confirm->setObjectName("repeat");
    for (auto edit : {password,confirm}) edit->setEchoMode(QLineEdit::Password);
    auto prompt = new QLabel;
    auto repeat = new QLabel("Повторите пароль");
    auto info = new QLabel;
    info->setWordWrap(true);
    info->setMinimumHeight(40);
    layout->addWidget(title);
    layout->addWidget(prompt);
    layout->addWidget(password);
    layout->addWidget(repeat);
    layout->addWidget(confirm);
    layout->addWidget(info);
    auto row = new QHBoxLayout;
    auto enter = new QPushButton;
    auto quit = new QPushButton("Выход");
    enter->setDefault(true);
    enter->setObjectName("enter");
    row->addStretch();
    row->addWidget(enter);
    row->addWidget(quit);
    layout->addLayout(row);
    auto update = [&] {
        title->setText(first ? "<b>Первичная настройка</b>" : "<b>Вход в программу</b>");
        prompt->setText(first ? "Новый пароль" : "Пароль");
        repeat->setVisible(first);
        confirm->setVisible(first);
        enter->setText(first ? "Сохранить пароль" : "Войти");
        info->setText(first ? "Задайте непустой пароль длиной до 256 знаков." : "");
        password->setFocus();
    };
    update();
    QObject::connect(quit, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(enter, &QPushButton::clicked, &dialog, [&] {
        try {
            if (first) {
                if (password->text() != confirm->text()) throw std::runtime_error("Пароли не совпадают. Повторите ввод.");
                access.setup(password->text());
                first = false;
                update();
                info->setStyleSheet("");
                info->setText("Пароль сохранён. Введите его для входа.");
                dialog.adjustSize();
            } else {
                if (!access.verify(password->text())) throw std::runtime_error("Неверный пароль. Повторите ввод.");
                dialog.accept();
            }
        } catch (const std::exception& e) {
            info->setStyleSheet("color:#b53028");
            info->setText(QString::fromUtf8(e.what()));
        }
        password->clear();
        confirm->clear();
        password->setFocus();
    });
    return dialog.exec() == QDialog::Accepted;
}
