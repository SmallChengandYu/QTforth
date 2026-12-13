#include "chatserver.h"

#include "chathub.h"
#include "chattask.h"
#include "chattcpserver.h"

#include <QThreadPool>
#include <QTimer>

ChatServer::ChatServer(QObject *parent)
    : QObject(parent)
    , m_server(new ChatTcpServer(this))
    , m_hub(new ChatHub(this))
    , m_pool(new QThreadPool(this))
{
    m_pool->setMaxThreadCount(16);
    m_pool->setExpiryTimeout(30000);

    connect(m_server, &ChatTcpServer::descriptorReady, this, &ChatServer::onDescriptorReady);
    connect(m_hub, &ChatHub::logLine, this, &ChatServer::logLine);
    connect(m_hub, &ChatHub::userListChanged, this, &ChatServer::userListChanged);
    connect(m_hub, &ChatHub::statisticsChanged, this, &ChatServer::onHubStatistics);

    // 线程数是动态的，用定时器刷新给界面（也方便观察线程复用情况）
    auto *timer = new QTimer(this);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, [this]() {
        emit statisticsChanged(m_hub->connectionCount(), m_hub->userCount(),
                               m_hub->messageCount(), m_pool->activeThreadCount());
    });
    timer->start();
}

ChatServer::~ChatServer()
{
    stop();
}

bool ChatServer::start(quint16 port, QString *error)
{
    if (m_server->isListening()) {
        m_port = m_server->serverPort();
        return true;
    }
    if (!m_server->listen(QHostAddress::Any, port)) {
        if (error) {
            *error = m_server->errorString();
        }
        emit logLine(QStringLiteral("[ERROR] 监听 %1 端口失败：%2")
                         .arg(port)
                         .arg(m_server->errorString()));
        return false;
    }
    m_port = m_server->serverPort();
    emit logLine(QStringLiteral("[LISTEN] 服务器已启动，监听 0.0.0.0:%1（线程池上限 %2）")
                     .arg(m_port)
                     .arg(m_pool->maxThreadCount()));
    emit runningChanged(true);
    return true;
}

void ChatServer::stop()
{
    if (!m_server->isListening()) {
        return;
    }
    m_server->close();
    emit logLine(QStringLiteral("[STOP] 停止接受新连接，正在关闭 %1 个连接……")
                     .arg(m_sessions.size()));

    // 通知每个连接主动断开，再等线程池把任务收尾
    const QList<ChatTask *> sessions = m_sessions;
    for (ChatTask *task : sessions) {
        if (task) {
            task->requestClose();
        }
    }
    m_pool->waitForDone(3000);

    for (ChatTask *task : m_sessions) {
        if (task) {
            task->disconnect(this);
            delete task;
        }
    }
    m_sessions.clear();

    emit logLine(QStringLiteral("[STOP] 服务器已停止"));
    emit userListChanged(QStringList());
    emit runningChanged(false);
}

bool ChatServer::isRunning() const
{
    return m_server->isListening();
}

quint16 ChatServer::port() const
{
    return m_port;
}

int ChatServer::poolSize() const
{
    return m_pool->maxThreadCount();
}

int ChatServer::activeThreads() const
{
    return m_pool->activeThreadCount();
}

int ChatServer::connectionCount() const
{
    return m_sessions.size();
}

void ChatServer::onDescriptorReady(qintptr descriptor)
{
    // 日志在主线程打印，连接编号才会与日志顺序一致（工作线程各自打印会乱序）
    const quint64 id = m_nextTaskId++;
    m_hub->log(QStringLiteral("[CONN] #%1 新连接进入线程池（当前连接 %2，活跃线程 %3）")
                   .arg(id)
                   .arg(m_sessions.size() + 1)
                   .arg(m_pool->activeThreadCount()));

    auto *task = new ChatTask(descriptor, m_hub, id, this);
    connect(task, &ChatTask::finished, this, &ChatServer::onTaskFinished, Qt::QueuedConnection);
    m_sessions.append(task);
    m_hub->addConnection(task);
    m_pool->start(task); // 由线程池调度，不手动开线程
}

void ChatServer::onTaskFinished(ChatTask *task)
{
    if (!task) {
        return;
    }
    m_sessions.removeAll(task);
    // 任务 run() 已返回，用 deleteLater 保证不在信号回调中直接销毁对象
    task->deleteLater();
}

void ChatServer::onHubStatistics(int connections, int users, int messages)
{
    Q_UNUSED(connections)
    emit statisticsChanged(m_hub->connectionCount(), users, messages, m_pool->activeThreadCount());
}
