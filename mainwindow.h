#pragma once
#include <QMainWindow>
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QUrl>
#include <QVariantList>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class QTreeWidgetItem;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(const QString &login, QWidget *parent = nullptr);
    ~MainWindow();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void onItemClicked(QTreeWidgetItem *item, int column);
    void onSend();
    void onAttach();
    void refreshMessages();
    void onTreeContextMenu(const QPoint &pos);
    void onAnchorClicked(const QUrl &url);

private:
    enum Kind { KindAll = 0, KindGroup = 1, KindUser = 2, KindHeader = 3 };

    void loadTree();
    void refreshTree();
    void selectItem(int kind, const QString &key);
    void showMessages();
    void updateHeader();
    QString convWhere(QVariantList &binds) const;
    QString convSig() const;
    QByteArray userPhoto(const QString &login);
    void changeMyPhoto();

    // группы (chat = название чата)
    void createGroup();
    void editGroup(const QString &chat);
    void deleteGroup(const QString &chat);
    void leaveGroup(const QString &chat);
    void addMembers(const QString &chat);
    void removeMembers(const QString &chat);
    bool canManageGroup(const QString &chat) const;
    int memberCount(const QString &chat) const;
    bool isMember(const QString &chat) const;

    // личный чат: группа из двух участников
    QString findPrivateChat(const QString &other) const;
    QString createPrivateChat(const QString &other);

    Ui::MainWindow *ui;
    QString m_login;
    bool m_isAdmin = false;
    int m_kind = KindAll;
    QString m_target;           // логин или название группы
    QString m_chat;             // название открытого чата (пусто, если личного чата ещё нет)
    QString m_title;
    QString m_lastSig;
    QByteArray m_pendingImage;
    QHash<QString, QByteArray> m_photos;
    QTimer *m_timer = nullptr;
    int m_tick = 0;
};