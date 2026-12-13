#include "chattask.h"

#include "chathub.h"
#include "protocol.h"

#include <QEventLoop>
#include <QHostAddress>
#include <QMutexLocker>
#include <QTcpSocket>
#include <QThread>

ChatTask::ChatTask(qintptr socketDescriptor, ChatHub *hub, quint64 id, QObject *parent)
    : QObject(parent)
    , m_id(id)
    , m_descriptor(socketDescriptor)
    , m_hub(hub)
{
    // 对象由 ChatHub 的持有者（ChatServer）管理生命周期，线程池不要自动 delete
    setAutoDelete(false);
}

ChatTask::~ChatTask()
{
    // run() 已返回才会被主线程释放，此时 m_socket 早已析构
    m_socket = nullptr;
    m_context = nullptr;
}

void ChatTask::run()
{
    // ---- 以下代码运行在线程池线程 ----
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(m_descriptor)) {
        m_hub->log(QStringLiteral("[ERROR] 连接 #%1 接管失败：%2")
                       .arg(m_id)
                       .arg(socket.errorString()));
        m_hub->removeConnection(this, nullptr);
        emit finished(this);
        return;
    }

    // 在"当前线程"创建上下文对象，它的 affinity 就是线程池线程；
    // 主线程后面通过它把写操作排队回来。
    QObject context;
    {
        QMutexLocker locker(&m_mutex);
        m_socket = &socket;
        m_context = &context;
        m_running = true;
        m_peer = QStringLiteral("%1:%2")
                     .arg(socket.peerAddress().toString())
                     .arg(socket.peerPort());
    }

    QObject::connect(&socket, &QTcpSocket::readyRead, &context, [this]() { processBuffer(); });
    QObject::connect(&socket, &QTcpSocket::disconnected, &context, [this]() {
        processBuffer(); // 把对端关闭前最后一批数据收完
    });

    m_hub->log(QStringLiteral("[RUN ] #%1 由工作线程 %2 接管 socket（%3）")
                   .arg(m_id)
                   .arg(reinterpret_cast<quintptr>(QThread::currentThreadId()), 0, 16)
                   .arg(m_peer));

    QEventLoop loop;
    QObject::connect(&socket, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    QObject::connect(&socket, &QAbstractSocket::errorOccurred, &loop,
                     [&loop](QAbstractSocket::SocketError) { loop.quit(); });
#else
    QObject::connect(&socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                     &loop, [&loop](QAbstractSocket::SocketError) { loop.quit(); });
#endif
    loop.exec();

    // 收尾：先摘掉 socket 指针，再注销用户，保证主线程之后不会往这里投递
    QString leftName;
    QString peer;
    {
        QMutexLocker locker(&m_mutex);
        m_running = false;
        m_socket = nullptr;
        m_context = nullptr;
        leftName = m_loggedIn ? m_name : QString();
        m_loggedIn = false;
        m_name.clear();
        peer = m_peer;
    }

    m_hub->removeConnection(this, &leftName);
    if (!leftName.isEmpty()) {
        m_hub->log(QStringLiteral("[QUIT] %1 断开连接（%2），已从在线列表移除")
                       .arg(leftName, peer));
        m_hub->broadcast(chat::systemText(QStringLiteral("%1 离开聊天室").arg(leftName)));
        broadcastUserList();
    } else {
        m_hub->log(QStringLiteral("[QUIT] 匿名连接 #%1（%2）断开").arg(m_id).arg(peer));
    }

    emit finished(this);
}

QString ChatTask::name() const
{
    QMutexLocker locker(&m_mutex);
    return m_name;
}

bool ChatTask::isLoggedIn() const
{
    QMutexLocker locker(&m_mutex);
    return m_loggedIn;
}

QString ChatTask::peerInfo() const
{
    QMutexLocker locker(&m_mutex);
    return m_peer;
}

void ChatTask::postMessage(const QByteArray &frame)
{
    QMutexLocker locker(&m_mutex);
    if (!m_running || !m_context || !m_socket) {
        return; // 连接已经结束，丢弃
    }
    // 排队到 socket 所属线程执行，避免跨线程直接操作 QTcpSocket
    QMetaObject::invokeMethod(
        m_context,
        [this, frame]() {
            if (m_socket) {
                m_socket->write(frame);
                m_socket->flush();
            }
        },
        Qt::QueuedConnection);
}

void ChatTask::requestClose()
{
    QMutexLocker locker(&m_mutex);
    if (!m_running || !m_context || !m_socket) {
        return;
    }
    QMetaObject::invokeMethod(
        m_context, [this]() {
            if (m_socket) {
                m_socket->disconnectFromHost();
            }
        },
        Qt::QueuedConnection);
}

void ChatTask::processBuffer()
{
    if (!m_socket) {
        return;
    }
    m_buffer.append(m_socket->readAll());

    int index = -1;
    while ((index = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(index).trimmed();
        m_buffer.remove(0, index + 1);
        if (line.isEmpty()) {
            continue;
        }
        handleFrame(line);
        if (!m_socket) {
            return; // handleFrame 里可能已经决定断开
        }
    }

    // 半包保护：单帧超过上限说明对端在乱发，直接断开，避免内存被吃满
    if (m_buffer.size() > chat::kMaxFrameSize) {
        m_hub->log(QStringLiteral("[WARN] #%1 单帧超过 %2 字节，强制断开")
                       .arg(m_id)
                       .arg(chat::kMaxFrameSize));
        sendNow(chat::errorText(QStringLiteral("单条消息过大")));
        if (m_socket) {
            m_socket->disconnectFromHost();
        }
    }
}

void ChatTask::handleFrame(const QByteArray &line)
{
    chat::Message msg;
    QString error;
    if (!chat::decode(line, &msg, &error)) {
        m_hub->log(QStringLiteral("[WARN] #%1 收到非法帧：%2").arg(m_id).arg(error));
        sendNow(chat::errorText(QStringLiteral("消息格式错误：%1").arg(error)));
        return;
    }

    if (msg.type == chat::msgType::Login) {
        if (isLoggedIn()) {
            sendNow(chat::errorText(QStringLiteral("当前连接已登录")));
            return;
        }
        // 协议里昵称字段名是 name，decode() 已把它映射到 from
        const QString name = msg.from;
        QString reason;
        QStringList usersAfter;
        if (!chat::validateName(name, &reason)
            || !m_hub->login(this, name.trimmed(), &reason, &usersAfter)) {
            sendNow(chat::loginFail(reason));
            m_hub->log(QStringLiteral("[WARN] #%1 登录失败：%2").arg(m_id).arg(reason));
            return;
        }
        {
            QMutexLocker locker(&m_mutex);
            m_name = name.trimmed();
            m_loggedIn = true;
        }
        m_hub->log(QStringLiteral("[JOIN] %1 登录成功（#%2，来自 %3，在线 %4 人）")
                       .arg(name.trimmed())
                       .arg(m_id)
                       .arg(peerInfo())
                       .arg(usersAfter.size()));
        sendNow(chat::loginOk(name.trimmed(), usersAfter));
        m_hub->broadcast(chat::systemText(QStringLiteral("%1 进入聊天室").arg(name.trimmed())), this);
        // 关键：用户列表变化必须下发给"所有人"（包括新登录者自己），
        // 否则老客户端会一直停留在旧的列表上，出现"列表不一致"的问题。
        broadcastUserList();
        return;
    }

    if (msg.type == chat::msgType::Chat) {
        if (!isLoggedIn()) {
            sendNow(chat::errorText(QStringLiteral("请先登录")));
            return;
        }
        QString text = msg.text;
        if (text.trimmed().isEmpty()) {
            return;
        }
        if (text.size() > chat::kMaxTextLength) {
            text = text.left(chat::kMaxTextLength);
        }
        m_hub->countMessage();
        m_hub->log(QStringLiteral("[MSG] %1: %2").arg(name()).arg(text));
        // 广播包含发送者自己：所有人都以服务器下发的顺序显示，不会出现
        // "本地先显示一次、服务器又回显一次"的重复消息。
        m_hub->broadcast(chat::chatMessage(name(), text));
        return;
    }

    if (msg.type == chat::msgType::Private) {
        if (!isLoggedIn()) {
            sendNow(chat::errorText(QStringLiteral("请先登录")));
            return;
        }
        if (msg.to.isEmpty() || msg.text.trimmed().isEmpty()) {
            sendNow(chat::errorText(QStringLiteral("私聊需要指定对象和内容")));
            return;
        }
        m_hub->countMessage();
        const QByteArray frame = chat::privateMessage(name(), msg.to, msg.text);
        if (!m_hub->sendTo(msg.to, frame)) {
            sendNow(chat::errorText(QStringLiteral("用户 %1 不在线").arg(msg.to)));
            m_hub->log(QStringLiteral("[WARN] %1 私聊 %2 失败：对方不在线").arg(name(), msg.to));
            return;
        }
        // 回显给发送者，保证双方看到同一份记录
        if (msg.to != name()) {
            sendNow(frame);
        }
        m_hub->log(QStringLiteral("[PRIV] %1 -> %2: %3").arg(name(), msg.to, msg.text));
        return;
    }

    if (msg.type == chat::msgType::Logout) {
        QString leftName;
        if (m_hub->logout(this, &leftName)) {
            m_hub->log(QStringLiteral("[LEAVE] %1 主动退出").arg(leftName));
            m_hub->broadcast(chat::systemText(QStringLiteral("%1 离开聊天室").arg(leftName)));
            broadcastUserList();
        }
        {
            QMutexLocker locker(&m_mutex);
            m_loggedIn = false;
            m_name.clear();
        }
        if (m_socket) {
            m_socket->disconnectFromHost();
        }
        return;
    }

    if (msg.type == chat::msgType::Ping) {
        sendNow(chat::pong());
        return;
    }

    m_hub->log(QStringLiteral("[WARN] #%1 未知消息类型：%2").arg(m_id).arg(msg.type));
    sendNow(chat::errorText(QStringLiteral("不支持的消息类型：%1").arg(msg.type)));
}

void ChatTask::broadcastUserList()
{
    m_hub->broadcast(chat::userList(m_hub->users()));
}

void ChatTask::sendNow(const QByteArray &frame)
{
    // 只允许在工作线程内调用
    if (m_socket) {
        m_socket->write(frame);
        m_socket->flush();
    }
}
