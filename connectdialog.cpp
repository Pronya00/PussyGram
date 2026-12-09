#include "connectdialog.h"

#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStandardPaths>
#include <QDir>

static QString settingsPath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
    + "/Pussygram";
    QDir().mkpath(dir);
    return dir + "/connection.ini";
}

ConnectDialog::ConnectDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Подключение к базе данных");
    setMinimumWidth(420);

    edHost = new QLineEdit;
    edPort = new QLineEdit;
    edDb   = new QLineEdit;
    edUser = new QLineEdit;
    edPass = new QLineEdit;
    edPass->setEchoMode(QLineEdit::Password);

    QSettings s(settingsPath(), QSettings::IniFormat);
    edHost->setText(s.value("db/host").toString());
    edPort->setText(s.value("db/port").toString());
    edDb->setText(s.value("db/name").toString());
    edUser->setText(s.value("db/user").toString());
    edPass->setText(s.value("db/pass").toString());

    auto *form = new QFormLayout;
    form->addRow("Сервер (хост):", edHost);
    form->addRow("Порт:", edPort);
    form->addRow("База данных:", edDb);
    form->addRow("Пользователь:", edUser);
    form->addRow("Пароль:", edPass);

    auto *btnNext = new QPushButton("Далее");
    auto *btnExit = new QPushButton("Выход");
    btnNext->setDefault(true);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(btnExit);
    buttons->addWidget(btnNext);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(form);
    lay->addLayout(buttons);

    connect(btnNext, &QPushButton::clicked, this, &ConnectDialog::onNext);
    connect(btnExit, &QPushButton::clicked, this, &QDialog::reject);
    connect(edPass, &QLineEdit::returnPressed, this, &ConnectDialog::onNext);
}

void ConnectDialog::onNext()
{
    const QString host = edHost->text().trimmed();
    const QString pass = edPass->text().trimmed();

    if (host.isEmpty() || edPort->text().trimmed().isEmpty() ||
        edDb->text().trimmed().isEmpty() || edUser->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Подключение",
                             "Заполните сервер, порт, базу данных и пользователя");
        return;
    }

    {
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue("db/host", host);
        s.setValue("db/port", edPort->text().trimmed());
        s.setValue("db/name", edDb->text().trimmed());
        s.setValue("db/user", edUser->text().trimmed());
        s.setValue("db/pass", pass);
        s.sync();
        if (s.status() != QSettings::NoError) {
            QMessageBox::warning(this, "Настройки",
                                 "Не удалось сохранить настройки в файл:\n" + settingsPath());
        }
    }

    QSqlDatabase db = QSqlDatabase::contains()
                          ? QSqlDatabase::database(QSqlDatabase::defaultConnection, false)
                          : QSqlDatabase::addDatabase("QPSQL");
    if (db.isOpen())
        db.close();

    db.setHostName(host);
    db.setPort(edPort->text().trimmed().toInt());
    db.setDatabaseName(edDb->text().trimmed());
    db.setUserName(edUser->text().trimmed());
    db.setPassword(pass);

    if (host.contains("neon.tech")) {
        QString endpoint = host.section('.', 0, 0);
        endpoint.remove("-pooler");
        db.setConnectOptions("sslmode=require;options=endpoint=" + endpoint);
    } else {
        db.setConnectOptions(QString());
    }

    setEnabled(false);
    bool ok = db.open();
    setEnabled(true);

    if (!ok) {
        QMessageBox::critical(this, "Ошибка подключения", db.lastError().text());
        return;
    }
    accept();
}
