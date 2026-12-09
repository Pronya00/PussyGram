
#include "logindialog.h"
#include "ui_logindialog.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QMessageBox>
#include <QCryptographicHash>

LoginDialog::LoginDialog(QWidget *parent)
    : QDialog(parent), ui(new Ui::LoginDialog)
{
    ui->setupUi(this);

    setWindowTitle("PussyGram — вход");
    ui->edPassword->setEchoMode(QLineEdit::Password);

    connect(ui->btnLogin, &QPushButton::clicked,
            this, &LoginDialog::onLogin);

    connect(ui->btnRegister, &QPushButton::clicked,
            this, &LoginDialog::onRegister);
}

LoginDialog::~LoginDialog()
{
    delete ui;
}

QString LoginDialog::hashPass(const QString &p)
{
    return QString(QCryptographicHash::hash(
                       p.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool LoginDialog::connectDb()
{
    return QSqlDatabase::database().isOpen();
}

void LoginDialog::onLogin()
{
    if (!connectDb()) return;

    QSqlQuery q;

    q.prepare("SELECT login FROM users "
              "WHERE login = ? AND password_hash = ?");

    q.addBindValue(ui->edLogin->text().trimmed());
    q.addBindValue(hashPass(ui->edPassword->text()));

    if (!q.exec()) {
        QMessageBox::warning(this, "Ошибка", q.lastError().text());
        return;
    }

    if (q.next()) {
        m_login = q.value(0).toString();
        accept();
    } else {
        QMessageBox::warning(this, "Вход",
                             "Неверный логин или пароль");
    }
}

void LoginDialog::onRegister()
{
    QString login = ui->edLogin->text().trimmed();
    QString name = ui->edName->text().trimmed();
    QString pass = ui->edPassword->text();

    if (login.isEmpty() || pass.isEmpty()) {
        QMessageBox::warning(this, "Регистрация",
                             "Введите логин и пароль");
        return;
    }

    if (login.contains('|')) {
        QMessageBox::warning(this, "Регистрация",
                             "Логин не должен содержать символ «|»");
        return;
    }

    if (name.isEmpty())
        name = login;

    if (!connectDb()) return;

    QSqlQuery q;

    q.prepare("INSERT INTO users(login, password_hash, display_name) "
              "VALUES(?, ?, ?)");

    q.addBindValue(login);
    q.addBindValue(hashPass(pass));
    q.addBindValue(name);

    if (!q.exec()) {
        QMessageBox::warning(
            this, "Регистрация",
            "Не удалось зарегистрироваться:\n" + q.lastError().text());
        return;
    }

    m_login = login;
    accept();
}
