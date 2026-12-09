#include "mainwindow.h"
#include "logindialog.h"
#include "connectdialog.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    ConnectDialog cd;
    if (cd.exec() != QDialog::Accepted)
        return 0;

    LoginDialog dlg;
    if (dlg.exec() != QDialog::Accepted)
        return 0;

    MainWindow w(dlg.login());
    w.show();
    return a.exec();
}
