#ifndef CHATSERVER_H
#define CHATSERVER_H

/**
 * @file chatserver.h
 * @brief 服务器门面：负责监听、把新连接丢进线程池、维护统计
 *
 * 主线程只做 accept（listen/nextPendingConnection 都是非阻塞的），
 * 真正耗时的收发与 JSON 解析都在线程池线程里完成，
 * 所以界面上即使 20 个客户端同时刷屏也不会卡死。
 */

#include <QList>
#include <QObject>
#include <QStringList>

class ChatTcpServer;
class QThreadPool;
class ChatHub;
class ChatTask;

class ChatServer : public QObject
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool start(quint16 port, QString *error = nullptr);
    void stop();

    bool isRunning() const;
    quint16 port() const;
    ChatHub *hub() const { return m_hub; }

    int poolSize() const;
    int activeThreads() const;
    int connectionCount() const;

signals:
    void logLine(const QString &line);
    void userListChanged(const QStringList &users);
    void statisticsChanged(int connections, int users, int messages, int threads);
    void runningChanged(bool running);

private slots:
    void onDescriptorReady(qintptr descriptor);
    void onTaskFinished(ChatTask *task);
    void onHubStatistics(int connections, int users, int messages);

private:
    ChatTcpServer *m_server = nullptr;
    ChatHub *m_hub = nullptr;
    QThreadPool *m_pool = nullptr;
    QList<ChatTask *> m_sessions;
    quint64 m_nextTaskId = 1;
    quint16 m_port = 0;
};

#endif // CHATSERVER_H
