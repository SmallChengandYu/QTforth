#include "chathub.h"

#include "chattask.h"

#include <QMutexLocker>

ChatHub::ChatHub(QObject *parent)
    : QObject(parent)
{
}

ChatHub::~ChatHub()
{
    QMutexLocker locker(&m_mutex);
    m_users.clear();
    m_connections.clear();
}

void ChatHub::addConnection(ChatTask *task)
{
    int connections = 0;
    int users = 0;
    {
        QMutexLocker locker(&m_mutex);
        if (!m_connections.contains(task)) {
            m_connections.append(task);
        }
        connections = m_connections.size();
        users = m_users.size();
    }
    emit statisticsChanged(connections, users, m_messages);
}

bool ChatHub::login(ChatTask *task, const QString &name, QString *error, QStringList *usersAfter)
{
    QStringList snapshot;
    int connections = 0;
    {
        QMutexLocker locker(&m_mutex);
        if (m_users.contains(name)) {
            if (error) {
                *error = QStringLiteral("昵称 \"%1\" 已被占用，请换一个").arg(name);
            }
            return false;
        }
        // 同一连接重复登录也算异常，避免一个连接占两个昵称
        for (auto it = m_users.constBegin(); it != m_users.constEnd(); ++it) {
            if (it.value() == task) {
                if (error) {
                    *error = QStringLiteral("当前连接已经登录过了");
                }
                return false;
            }
        }
        m_users.insert(name, task);
        if (!m_connections.contains(task)) {
            m_connections.append(task);
        }
        snapshot = usersLocked();
        connections = m_connections.size();
    }
    if (usersAfter) {
        *usersAfter = snapshot;
    }
    emit userListChanged(snapshot);
    emit statisticsChanged(connections, snapshot.size(), m_messages);
    return true;
}

bool ChatHub::logout(ChatTask *task, QString *leftName)
{
    QString removed;
    QStringList snapshot;
    int connections = 0;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_users.begin(); it != m_users.end(); ++it) {
            if (it.value() == task) {
                removed = it.key();
                m_users.erase(it);
                break;
            }
        }
        if (removed.isEmpty()) {
            return false;
        }
        snapshot = usersLocked();
        connections = m_connections.size();
    }
    if (leftName) {
        *leftName = removed;
    }
    emit userListChanged(snapshot);
    emit statisticsChanged(connections, snapshot.size(), m_messages);
    return true;
}

void ChatHub::removeConnection(ChatTask *task, QString *leftName)
{
    QString removed;
    QStringList snapshot;
    int connections = 0;
    {
        QMutexLocker locker(&m_mutex);
        m_connections.removeAll(task);
        for (auto it = m_users.begin(); it != m_users.end();) {
            if (it.value() == task) {
                removed = it.key();
                it = m_users.erase(it);
            } else {
                ++it;
            }
        }
        snapshot = usersLocked();
        connections = m_connections.size();
    }
    if (leftName) {
        *leftName = removed;
    }
    if (!removed.isEmpty()) {
        emit userListChanged(snapshot);
    }
    emit statisticsChanged(connections, snapshot.size(), m_messages);
}

QStringList ChatHub::users() const
{
    QMutexLocker locker(&m_mutex);
    return usersLocked();
}

int ChatHub::userCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_users.size();
}

int ChatHub::connectionCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_connections.size();
}

int ChatHub::messageCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_messages;
}

int ChatHub::broadcast(const QByteArray &frame, ChatTask *except)
{
    int delivered = 0;
    // 持锁期间只做"投递"（投递本身是非阻塞的：把写操作排到对方的线程队列里），
    // 这样既保证了遍历时用户表不被修改，也不会因为写 socket 而长时间阻塞。
    QMutexLocker locker(&m_mutex);
    for (auto it = m_users.constBegin(); it != m_users.constEnd(); ++it) {
        if (it.value() == except) {
            continue;
        }
        if (it.value()) {
            it.value()->postMessage(frame);
            ++delivered;
        }
    }
    return delivered;
}

bool ChatHub::sendTo(const QString &name, const QByteArray &frame)
{
    ChatTask *task = nullptr;
    {
        QMutexLocker locker(&m_mutex);
        task = m_users.value(name, nullptr);
        if (task) {
            task->postMessage(frame);
        }
    }
    return task != nullptr;
}

void ChatHub::countMessage()
{
    int connections = 0;
    int users = 0;
    int messages = 0;
    {
        QMutexLocker locker(&m_mutex);
        ++m_messages;
        connections = m_connections.size();
        users = m_users.size();
        messages = m_messages;
    }
    emit statisticsChanged(connections, users, messages);
}

void ChatHub::log(const QString &text)
{
    // 工作线程里调用也安全：AutoConnection 会把它排队投递到主线程的接收者
    emit logLine(text);
}

QStringList ChatHub::usersLocked() const
{
    QStringList names = m_users.keys();
    names.sort();
    return names;
}
