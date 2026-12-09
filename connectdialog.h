#pragma once
#include <QDialog>

class QLineEdit;

class ConnectDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ConnectDialog(QWidget *parent = nullptr);

private slots:
    void onNext();

private:
    QLineEdit *edHost;
    QLineEdit *edPort;
    QLineEdit *edDb;
    QLineEdit *edUser;
    QLineEdit *edPass;
};
