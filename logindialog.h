#pragma once
#include <QDialog>
#include <QString>

namespace Ui { class LoginDialog; }

class LoginDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LoginDialog(QWidget *parent = nullptr);
    ~LoginDialog();
    QString login() const { return m_login; }

private slots:
    void onLogin();
    void onRegister();

private:
    bool connectDb();
    static QString hashPass(const QString &p);

    Ui::LoginDialog *ui;
    QString m_login;
};
