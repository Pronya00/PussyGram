#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QSqlQuery>
#include <QSqlError>
#include <QSqlDatabase>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QFileDialog>
#include <QMessageBox>
#include <QImage>
#include <QBuffer>
#include <QTimer>
#include <QScrollBar>
#include <QMenu>
#include <QInputDialog>
#include <QDialog>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QTimeZone>
#include <QDateTime>
#include <QTextBrowser>
#include <QUrl>
#include <QKeyEvent>

static const QString kAllChat = QStringLiteral("Все пользователи");

// ---------- вспомогательные функции ----------

static QString privateName(const QString &a, const QString &b)
{
    return a < b ? a + "|" + b : b + "|" + a;
}

static QStringList pickUsers(QWidget *parent, const QString &title,
                             const QString &sql, const QVariantList &binds)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.resize(320, 460);

    auto *lay = new QVBoxLayout(&dlg);
    auto *search = new QLineEdit;
    search->setPlaceholderText("Поиск по имени...");
    auto *list = new QListWidget;
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setStyleSheet(
        "QListWidget::indicator { width: 16px; height: 16px; border: 1px solid #999; "
        "border-radius: 3px; background: #2b2b2b; }"
        "QListWidget::indicator:checked { background: #4a90e2; }");
    auto *btnAll = new QPushButton("Отметить всех");
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(search);
    lay->addWidget(list);
    lay->addWidget(btnAll);
    lay->addWidget(box);

    auto setChecked = [](QListWidgetItem *it, bool on) {
        it->setCheckState(on ? Qt::Checked : Qt::Unchecked);
        it->setBackground(on ? QBrush(QColor(74, 144, 226, 90)) : QBrush(Qt::NoBrush));
    };

    QSqlQuery q;
    q.prepare(sql);
    for (const QVariant &b : binds)
        q.addBindValue(b);
    if (q.exec()) {
        while (q.next()) {
            auto *it = new QListWidgetItem(q.value(1).toString(), list);
            it->setData(Qt::UserRole, q.value(0).toString());
            it->setFlags(it->flags() & ~Qt::ItemIsUserCheckable);
            setChecked(it, false);
        }
    }

    QObject::connect(list, &QListWidget::itemClicked, [setChecked](QListWidgetItem *it) {
        setChecked(it, it->checkState() != Qt::Checked);
    });

    QObject::connect(btnAll, &QPushButton::clicked, [list, setChecked]() {
        for (int i = 0; i < list->count(); ++i)
            if (!list->item(i)->isHidden())
                setChecked(list->item(i), true);
    });

    QObject::connect(search, &QLineEdit::textChanged, [list](const QString &t) {
        for (int i = 0; i < list->count(); ++i)
            list->item(i)->setHidden(!list->item(i)->text().contains(t, Qt::CaseInsensitive));
    });

    QObject::connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    QStringList logins;
    if (dlg.exec() == QDialog::Accepted) {
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->checkState() == Qt::Checked)
                logins << list->item(i)->data(Qt::UserRole).toString();
    }
    return logins;
}

static QByteArray pickSmallImage(QWidget *parent, const QString &title)
{
    QString path = QFileDialog::getOpenFileName(parent, title, QString(),
                                                "Images (*.png *.jpg *.jpeg *.bmp)");
    if (path.isEmpty()) return QByteArray();
    QImage img(path);
    if (img.isNull()) return QByteArray();
    img = img.scaled(128, 128, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "JPEG", 85);
    return bytes;
}

// ---------- конструктор ----------

MainWindow::MainWindow(const QString &login, QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), m_login(login)
{
    ui->setupUi(this);

    QSqlQuery me;
    me.prepare("SELECT is_admin FROM users WHERE login = ?");
    me.addBindValue(m_login);
    if (me.exec() && me.next())
        m_isAdmin = me.value(0).toBool();

    setWindowTitle(m_isAdmin ? "PussyGram — admin" : "PussyGram");
    ui->treeChats->setHeaderHidden(true);
    ui->lblTitle->setTextFormat(Qt::RichText);
    ui->lblTitle->setWordWrap(true);
    ui->browser->setOpenLinks(false);

    ui->edMessage->installEventFilter(this);

    connect(ui->treeChats, &QTreeWidget::itemClicked, this, &MainWindow::onItemClicked);
    connect(ui->btnSend, &QPushButton::clicked, this, &MainWindow::onSend);
    connect(ui->btnAttach, &QPushButton::clicked, this, &MainWindow::onAttach);
    connect(ui->browser, &QTextBrowser::anchorClicked, this, &MainWindow::onAnchorClicked);

    ui->treeChats->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeChats, &QTreeWidget::customContextMenuRequested,
            this, &MainWindow::onTreeContextMenu);

    loadTree();
    if (ui->treeChats->topLevelItemCount() > 0) {
        QTreeWidgetItem *first = ui->treeChats->topLevelItem(0);
        ui->treeChats->setCurrentItem(first);
        onItemClicked(first, 0);
    }

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &MainWindow::refreshMessages);
    m_timer->start(2000);
}

MainWindow::~MainWindow() { delete ui; }

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == ui->edMessage && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            if (ke->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::ShiftModifier))
                ui->edMessage->insertPlainText("\n");
            else
                onSend();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

// ---------- дерево ----------

void MainWindow::loadTree()
{
    ui->treeChats->clear();

    // «Все пользователи»: общий чат + список людей для личных чатов
    auto *all = new QTreeWidgetItem(ui->treeChats, QStringList(kAllChat));
    all->setData(0, Qt::UserRole, KindAll);
    all->setData(0, Qt::UserRole + 1, QString());

    QSqlQuery q;
    q.prepare("SELECT login, display_name FROM users "
              "WHERE login <> ? ORDER BY display_name");
    q.addBindValue(m_login);
    if (q.exec()) {
        while (q.next()) {
            auto *u = new QTreeWidgetItem(all, QStringList(q.value(1).toString()));
            u->setData(0, Qt::UserRole, KindUser);
            u->setData(0, Qt::UserRole + 1, q.value(0).toString());
        }
    }

    // «Мои группы»: чаты, где я участник, кроме общего и чатов из двух человек
    auto *groups = new QTreeWidgetItem(ui->treeChats, QStringList("Мои группы"));
    groups->setData(0, Qt::UserRole, KindHeader);

    QSqlQuery g;
    g.prepare("SELECT cg.name FROM chat_groups cg "
              "JOIN group_members gm ON gm.group_name = cg.name "
              "WHERE gm.user_login = ? AND cg.name <> ? AND cg.name NOT LIKE '%|%' "
              "ORDER BY cg.name");
    g.addBindValue(m_login);
    g.addBindValue(kAllChat);
    if (g.exec()) {
        while (g.next()) {
            QString name = g.value(0).toString();
            auto *item = new QTreeWidgetItem(groups, QStringList(name));
            item->setData(0, Qt::UserRole, KindGroup);
            item->setData(0, Qt::UserRole + 1, name);
        }
    }

    ui->treeChats->expandAll();
}

void MainWindow::selectItem(int kind, const QString &key)
{
    QTreeWidgetItemIterator it(ui->treeChats);
    while (*it) {
        if ((*it)->data(0, Qt::UserRole).toInt() == kind &&
            (*it)->data(0, Qt::UserRole + 1).toString() == key) {
            ui->treeChats->setCurrentItem(*it);
            onItemClicked(*it, 0);
            return;
        }
        ++it;
    }
}

void MainWindow::refreshTree()
{
    int kind = m_kind;
    QString key = m_target;
    m_photos.clear();
    loadTree();

    bool found = false;
    QTreeWidgetItemIterator it(ui->treeChats);
    while (*it) {
        if ((*it)->data(0, Qt::UserRole).toInt() == kind &&
            (*it)->data(0, Qt::UserRole + 1).toString() == key) {
            ui->treeChats->setCurrentItem(*it);
            found = true;
            break;
        }
        ++it;
    }

    // открытой группы больше нет в списке (удалили, вышли) — переходим на первый чат
    if (!found && ui->treeChats->topLevelItemCount() > 0) {
        QTreeWidgetItem *first = ui->treeChats->topLevelItem(0);
        ui->treeChats->setCurrentItem(first);
        onItemClicked(first, 0);
        return;
    }
    updateHeader();
}

void MainWindow::onItemClicked(QTreeWidgetItem *item, int)
{
    int kind = item->data(0, Qt::UserRole).toInt();
    if (kind == KindHeader)
        return;

    m_kind = kind;
    m_target = item->data(0, Qt::UserRole + 1).toString();
    m_title = item->text(0);

    if (m_kind == KindGroup)
        m_chat = m_target;
    else if (m_kind == KindUser)
        m_chat = findPrivateChat(m_target);     // пусто, если чата ещё нет
    else
        m_chat = kAllChat;

    m_lastSig.clear();
    updateHeader();
    showMessages();
}

// ---------- переписка ----------

QString MainWindow::convWhere(QVariantList &b) const
{
    b << m_chat;
    return "m.chat_name = ?";
}

QString MainWindow::convSig() const
{
    QVariantList b;
    QString w = convWhere(b);
    QSqlQuery q;
    q.prepare("SELECT COALESCE(MAX(m.id), 0)::text || ':' || COUNT(*)::text "
              "FROM messages m WHERE " + w);
    for (const QVariant &v : b)
        q.addBindValue(v);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return QString();
}

QByteArray MainWindow::userPhoto(const QString &login)
{
    if (m_photos.contains(login))
        return m_photos.value(login);
    QSqlQuery q;
    q.prepare("SELECT photo FROM users WHERE login = ?");
    q.addBindValue(login);
    QByteArray ph;
    if (q.exec() && q.next())
        ph = q.value(0).toByteArray();
    m_photos.insert(login, ph);
    return ph;
}

void MainWindow::showMessages()
{
    QVariantList b;
    QString w = convWhere(b);
    QSqlQuery q;
    q.prepare("SELECT m.id, m.sender, u.display_name, m.body, m.image, m.sent_at "
              "FROM messages m JOIN users u ON u.login = m.sender "
              "WHERE " + w + " ORDER BY m.id");
    for (const QVariant &v : b)
        q.addBindValue(v);
    if (!q.exec()) {
        QMessageBox::warning(this, "Ошибка", q.lastError().text());
        return;
    }

    QString html;
    while (q.next()) {
        int msgId = q.value(0).toInt();
        QString sender = q.value(1).toString();
        bool mine = (sender == m_login);
        QString name = q.value(2).toString().toHtmlEscaped();
        QString body = q.value(3).toString().toHtmlEscaped().replace("\n", "<br>");
        QByteArray img = q.value(4).toByteArray();

        QDateTime raw = q.value(5).toDateTime();
        QDateTime utc(raw.date(), raw.time(), QTimeZone::UTC);
        QString time = utc.toLocalTime().toString("dd.MM HH:mm");

        QByteArray ph = userPhoto(sender);
        QString avatar = ph.isEmpty()
                             ? "<td width='48' valign='top' align='center'><span style='font-size:28px'>🐱</span></td>"
                             : "<td width='48' valign='top'><img src='data:image/jpeg;base64," +
                                   QString::fromLatin1(ph.toBase64()) + "' width='40' height='40'></td>";

        QString tools;
        if (mine || m_isAdmin)
            tools = " <a href='del:" + QString::number(msgId) + "'>✕</a>";

        QString text = "<td align='" + QString(mine ? "right" : "left") + "'>"
                                                                          "<b>" + name + "</b> <small>" + time + "</small>" + tools + "<br>";
        if (!body.isEmpty())
            text += body + "<br>";
        if (!img.isEmpty())
            text += "<img src='data:image/jpeg;base64," + QString::fromLatin1(img.toBase64()) + "' width='250'>";
        text += "</td>";

        html += "<table width='100%'><tr>" + (mine ? text + avatar : avatar + text) + "</tr></table><hr>";
    }

    m_lastSig = convSig();
    ui->browser->setHtml(html);
    ui->browser->verticalScrollBar()->setValue(ui->browser->verticalScrollBar()->maximum());
}

void MainWindow::refreshMessages()
{
    if (++m_tick % 10 == 0)
        refreshTree();

    // человек мог первым написать мне: личный чат появился, пока я смотрел пустой
    if (m_kind == KindUser && m_chat.isEmpty()) {
        QString c = findPrivateChat(m_target);
        if (!c.isEmpty()) {
            m_chat = c;
            m_lastSig.clear();
        }
    }

    if (convSig() != m_lastSig)
        showMessages();
}

void MainWindow::onAnchorClicked(const QUrl &url)
{
    const QString s = url.toString();
    if (!s.startsWith("del:")) return;
    int id = s.mid(4).toInt();

    if (QMessageBox::question(this, "Удаление", "Удалить сообщение?") != QMessageBox::Yes)
        return;

    QSqlQuery u;
    if (m_isAdmin) {
        u.prepare("DELETE FROM messages WHERE id = ?");
        u.addBindValue(id);
    } else {
        u.prepare("DELETE FROM messages WHERE id = ? AND sender = ?");
        u.addBindValue(id);
        u.addBindValue(m_login);
    }
    u.exec();
    showMessages();
}

// ---------- заголовок ----------

void MainWindow::updateHeader()
{
    QString title = m_title;
    QString desc;
    QByteArray photo;

    if (m_kind == KindGroup || m_kind == KindAll) {
        QSqlQuery q;
        q.prepare("SELECT description, photo FROM chat_groups WHERE name = ?");
        q.addBindValue(m_chat);
        if (q.exec() && q.next()) {
            desc  = q.value(0).toString();
            photo = q.value(1).toByteArray();
        }
    } else if (m_kind == KindUser) {
        photo = userPhoto(m_target);
    }

    QString html = "<table><tr>";
    if (!photo.isEmpty())
        html += "<td><img src='data:image/jpeg;base64," +
                QString::fromLatin1(photo.toBase64()) +
                "' width='56' height='56'>&nbsp;&nbsp;</td>";
    html += "<td><b style='font-size:16px'>" + title.toHtmlEscaped() + "</b>";
    if (!desc.isEmpty())
        html += "<br>" + desc.toHtmlEscaped().replace("\n", "<br>");
    html += "</td></tr></table>";

    ui->lblTitle->setText(html);
}

// ---------- отправка ----------

void MainWindow::onAttach()
{
    QString path = QFileDialog::getOpenFileName(this, "Выберите картинку", QString(),
                                                "Images (*.png *.jpg *.jpeg *.bmp)");
    if (path.isEmpty()) return;

    QImage img(path);
    if (img.isNull()) {
        QMessageBox::warning(this, "Ошибка", "Не удалось открыть картинку");
        return;
    }
    if (img.width() > 800)
        img = img.scaledToWidth(800, Qt::SmoothTransformation);

    m_pendingImage.clear();
    QBuffer buf(&m_pendingImage);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "JPEG", 80);
    ui->btnAttach->setText("Картинка ✓");
}

void MainWindow::onSend()
{
    QString text = ui->edMessage->toPlainText().trimmed();
    if (text.isEmpty() && m_pendingImage.isEmpty())
        return;

    QString chat = m_chat;

    if (m_kind == KindUser && chat.isEmpty()) {
        // первое сообщение человеку: создаём чат из двух участников
        chat = createPrivateChat(m_target);
        if (chat.isEmpty())
            return;
        m_chat = chat;
    } else if (chat != kAllChat && !isMember(chat)) {
        QMessageBox::warning(this, "Отправка", "Вы не состоите в этом чате");
        return;
    }

    if (chat.isEmpty()) {
        QMessageBox::warning(this, "Отправка", "Чат не найден");
        return;
    }

    QVariant nullStr(QMetaType::fromType<QString>());
    QVariant nullBytes(QMetaType::fromType<QByteArray>());

    QSqlQuery q;
    q.prepare("INSERT INTO messages(sender, chat_name, body, image) VALUES (?, ?, ?, ?)");
    q.addBindValue(m_login);
    q.addBindValue(chat);
    q.addBindValue(text.isEmpty() ? nullStr : QVariant(text));
    q.addBindValue(m_pendingImage.isEmpty() ? nullBytes : QVariant(m_pendingImage));

    if (!q.exec()) {
        QMessageBox::warning(this, "Ошибка отправки", q.lastError().text());
        return;
    }

    ui->edMessage->clear();
    m_pendingImage.clear();
    ui->btnAttach->setText("Картинка");

    showMessages();
}

// ---------- личные чаты ----------

QString MainWindow::findPrivateChat(const QString &other) const
{
    QSqlQuery q;
    q.prepare("SELECT name FROM chat_groups WHERE name IN (?, ?) LIMIT 1");
    q.addBindValue(m_login + "|" + other);
    q.addBindValue(other + "|" + m_login);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return QString();
}

QString MainWindow::createPrivateChat(const QString &other)
{
    const QString name = privateName(m_login, other);

    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return QString();
    }

    QSqlQuery q;
    q.prepare("INSERT INTO chat_groups(name, created_by) VALUES (?, ?)");
    q.addBindValue(name);
    q.addBindValue(m_login);
    if (!q.exec()) {
        db.rollback();
        // возможно, собеседник создал этот чат в ту же секунду
        QString existing = findPrivateChat(other);
        if (!existing.isEmpty())
            return existing;
        QMessageBox::warning(this, "Ошибка создания чата", q.lastError().text());
        return QString();
    }

    for (const QString &l : QStringList{m_login, other}) {
        QSqlQuery m;
        m.prepare("INSERT INTO group_members(group_name, user_login) VALUES (?, ?)");
        m.addBindValue(name);
        m.addBindValue(l);
        if (!m.exec()) {
            db.rollback();
            QMessageBox::warning(this, "Ошибка создания чата", m.lastError().text());
            return QString();
        }
    }

    if (!db.commit()) {
        db.rollback();
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return QString();
    }
    return name;
}

// ---------- меню дерева ----------

void MainWindow::onTreeContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = ui->treeChats->itemAt(pos);

    if (item) {
        ui->treeChats->setCurrentItem(item);
        onItemClicked(item, 0);
    }

    int kind = item ? item->data(0, Qt::UserRole).toInt() : -1;
    QString chat = (item && kind == KindGroup)
                       ? item->data(0, Qt::UserRole + 1).toString() : QString();

    QMenu menu(this);

    QAction *aCreate  = menu.addAction("Создать группу...");
    QAction *aPhoto   = menu.addAction("Сменить моё фото...");
    QAction *aRefresh = menu.addAction("Обновить список");

    QAction *aEdit = nullptr, *aAdd = nullptr, *aRemove = nullptr;
    QAction *aDelete = nullptr, *aLeave = nullptr;

    if (kind == KindGroup) {
        menu.addSeparator();

        // фото и описание могут менять все участники
        aEdit = menu.addAction("Изменить фото и описание...");

        if (canManageGroup(chat)) {
            aAdd    = menu.addAction("Добавить участников...");
            aRemove = menu.addAction("Удалить участников...");
            aDelete = menu.addAction("Удалить группу");
        }

        aLeave = menu.addAction("Покинуть группу");
    }

    QAction *chosen = menu.exec(ui->treeChats->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == aCreate)       createGroup();
    else if (chosen == aPhoto)   changeMyPhoto();
    else if (chosen == aRefresh) refreshTree();
    else if (chosen == aEdit)    editGroup(chat);
    else if (chosen == aAdd)     addMembers(chat);
    else if (chosen == aRemove)  removeMembers(chat);
    else if (chosen == aDelete)  deleteGroup(chat);
    else if (chosen == aLeave)   leaveGroup(chat);
}

void MainWindow::changeMyPhoto()
{
    QByteArray bytes = pickSmallImage(this, "Выберите ваше фото");
    if (bytes.isEmpty()) return;

    QSqlQuery q;
    q.prepare("UPDATE users SET photo = ? WHERE login = ?");
    q.addBindValue(bytes);
    q.addBindValue(m_login);
    if (!q.exec()) {
        QMessageBox::warning(this, "Ошибка", q.lastError().text());
        return;
    }
    m_photos.remove(m_login);
    updateHeader();
    showMessages();
}

// ---------- группы ----------

int MainWindow::memberCount(const QString &chat) const
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM group_members WHERE group_name = ?");
    q.addBindValue(chat);
    return (q.exec() && q.next()) ? q.value(0).toInt() : 0;
}

bool MainWindow::isMember(const QString &chat) const
{
    QSqlQuery q;
    q.prepare("SELECT 1 FROM group_members WHERE group_name = ? AND user_login = ?");
    q.addBindValue(chat);
    q.addBindValue(m_login);
    return q.exec() && q.next();
}

bool MainWindow::canManageGroup(const QString &chat) const
{
    if (m_isAdmin)
        return true;

    QSqlQuery q;
    q.prepare("SELECT created_by FROM chat_groups WHERE name = ?");
    q.addBindValue(chat);
    return q.exec() && q.next() && q.value(0).toString() == m_login;
}

void MainWindow::createGroup()
{
    bool ok = false;

    QString name = QInputDialog::getText(
                       this, "Создание группы", "Название группы:",
                       QLineEdit::Normal, "", &ok).trimmed();
    if (!ok || name.isEmpty())
        return;

    if (name.length() > 20) {
        QMessageBox::warning(this, "Ошибка", "Название не должно превышать 20 символов");
        return;
    }
    if (name.contains('|')) {
        QMessageBox::warning(this, "Ошибка", "В названии нельзя использовать символ «|»");
        return;
    }

    QString description = QInputDialog::getMultiLineText(
        this, "Создание группы", "Описание группы:", "", &ok);
    if (!ok)
        return;

    QByteArray photo = pickSmallImage(this, "Выберите фото группы (можно отменить)");

    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return;
    }

    QSqlQuery q;
    q.prepare("INSERT INTO chat_groups(name, description, photo, created_by) "
              "VALUES (?, ?, ?, ?)");
    q.addBindValue(name);
    q.addBindValue(description);
    q.addBindValue(photo.isEmpty() ? QVariant(QMetaType::fromType<QByteArray>())
                                   : QVariant(photo));
    q.addBindValue(m_login);

    if (!q.exec()) {
        db.rollback();
        QString err = q.lastError().text();
        if (err.contains("duplicate key"))
            err = "Группа с таким названием уже существует";
        QMessageBox::warning(this, "Ошибка создания группы", err);
        return;
    }

    QSqlQuery member;
    member.prepare("INSERT INTO group_members(group_name, user_login) VALUES (?, ?)");
    member.addBindValue(name);
    member.addBindValue(m_login);
    if (!member.exec()) {
        db.rollback();
        QMessageBox::warning(this, "Ошибка добавления создателя", member.lastError().text());
        return;
    }

    if (!db.commit()) {
        db.rollback();
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return;
    }

    refreshTree();
    selectItem(KindGroup, name);
    QMessageBox::information(this, "Готово", "Группа успешно создана!");
}

void MainWindow::editGroup(const QString &chat)
{
    if (chat == kAllChat || chat.contains('|')) {
        QMessageBox::information(this, "Изменение",
                                 "У личного и общего чата нет описания и фото");
        return;
    }
    if (!m_isAdmin && !isMember(chat)) {
        QMessageBox::warning(this, "Доступ запрещён", "Вы не состоите в этой группе");
        return;
    }

    QSqlQuery q;
    q.prepare("SELECT description FROM chat_groups WHERE name = ?");
    q.addBindValue(chat);
    QString cur;
    if (q.exec() && q.next())
        cur = q.value(0).toString();

    bool ok = false;
    QString desc = QInputDialog::getMultiLineText(
        this, "Описание группы", "Описание:", cur, &ok);

    if (ok) {
        QSqlQuery u;
        u.prepare("UPDATE chat_groups SET description = ? WHERE name = ?");
        u.addBindValue(desc);
        u.addBindValue(chat);
        if (!u.exec())
            QMessageBox::warning(this, "Ошибка", u.lastError().text());
    }

    QByteArray bytes = pickSmallImage(this, "Фото группы (можно отменить)");
    if (!bytes.isEmpty()) {
        QSqlQuery u;
        u.prepare("UPDATE chat_groups SET photo = ? WHERE name = ?");
        u.addBindValue(bytes);
        u.addBindValue(chat);
        if (!u.exec())
            QMessageBox::warning(this, "Ошибка", u.lastError().text());
    }

    updateHeader();
}

void MainWindow::addMembers(const QString &chat)
{
    if (!canManageGroup(chat)) {
        QMessageBox::warning(this, "Доступ запрещён",
                             "У вас нет прав для управления этой группой");
        return;
    }

    QStringList logins = pickUsers(
        this, "Добавить участников",
        "SELECT login, display_name FROM users "
        "WHERE login NOT IN (SELECT user_login FROM group_members WHERE group_name = ?) "
        "ORDER BY display_name",
        {chat});

    if (logins.isEmpty())
        return;

    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return;
    }

    for (const QString &login : logins) {
        QSqlQuery q;
        q.prepare("INSERT INTO group_members(group_name, user_login) VALUES (?, ?)");
        q.addBindValue(chat);
        q.addBindValue(login);
        if (!q.exec()) {
            db.rollback();
            QMessageBox::warning(this, "Ошибка добавления", q.lastError().text());
            return;
        }
    }

    if (!db.commit()) {
        db.rollback();
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return;
    }

    refreshTree();
    QMessageBox::information(this, "Готово", "Участники добавлены.");
}

void MainWindow::removeMembers(const QString &chat)
{
    if (!canManageGroup(chat)) {
        QMessageBox::warning(this, "Доступ запрещён",
                             "У вас нет прав для управления этой группой");
        return;
    }

    QStringList logins = pickUsers(
        this, "Удалить участников",
        "SELECT u.login, u.display_name FROM users u "
        "JOIN group_members gm ON gm.user_login = u.login "
        "WHERE gm.group_name = ? "
        "AND u.login <> COALESCE((SELECT created_by FROM chat_groups WHERE name = ?), '') "
        "ORDER BY u.display_name",
        {chat, chat});

    if (logins.isEmpty())
        return;

    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return;
    }

    for (const QString &login : logins) {
        QSqlQuery q;
        q.prepare("DELETE FROM group_members WHERE group_name = ? AND user_login = ?");
        q.addBindValue(chat);
        q.addBindValue(login);
        if (!q.exec()) {
            db.rollback();
            QMessageBox::warning(this, "Ошибка удаления", q.lastError().text());
            return;
        }
    }

    if (!db.commit()) {
        db.rollback();
        QMessageBox::warning(this, "Ошибка", db.lastError().text());
        return;
    }

    refreshTree();
    QMessageBox::information(this, "Готово", "Участники удалены.");
}

void MainWindow::deleteGroup(const QString &chat)
{
    if (chat == kAllChat || chat.contains('|') || !canManageGroup(chat)) {
        QMessageBox::warning(this, "Доступ запрещён",
                             "Эту группу нельзя удалить");
        return;
    }

    if (QMessageBox::question(this, "Удаление группы",
                              "Удалить группу «" + chat + "» вместе со всей перепиской?") != QMessageBox::Yes)
        return;

    QSqlQuery q;
    q.prepare("DELETE FROM chat_groups WHERE name = ?");
    q.addBindValue(chat);
    if (!q.exec()) {
        QMessageBox::warning(this, "Ошибка", q.lastError().text());
        return;
    }

    refreshTree();
    QMessageBox::information(this, "Готово", "Группа удалена.");
}

void MainWindow::leaveGroup(const QString &chat)
{
    QSqlQuery owner;
    owner.prepare("SELECT created_by FROM chat_groups WHERE name = ?");
    owner.addBindValue(chat);

    if (!owner.exec() || !owner.next()) {
        QMessageBox::warning(this, "Ошибка", "Группа не найдена");
        return;
    }

    if (owner.value(0).toString() == m_login) {
        QMessageBox::warning(this, "Выход из группы",
                             "Создатель группы не может покинуть её. Её можно удалить.");
        return;
    }

    if (QMessageBox::question(this, "Выход из группы",
                              "Вы действительно хотите покинуть группу «" + chat + "»?")
        != QMessageBox::Yes)
        return;

    QSqlQuery q;
    q.prepare("DELETE FROM group_members WHERE group_name = ? AND user_login = ?");
    q.addBindValue(chat);
    q.addBindValue(m_login);
    if (!q.exec()) {
        QMessageBox::warning(this, "Ошибка", q.lastError().text());
        return;
    }

    refreshTree();
    QMessageBox::information(this, "Готово", "Вы покинули группу.");
}