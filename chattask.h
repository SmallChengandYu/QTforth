#ifndef CHATTASK_H
#define CHATTASK_H

/**
 * @file chattask.h
 * @brief 一个客户端连接 = 一个线程池任务
 *
 * 为什么用 QRunnable + 线程池（而不是 QThread::create 一连接一线程）：
 *   - 连接数不可控，一线程一连接在几百个客户端时会耗尽句柄；
 *   - QThreadPool 复用线程，任务结束后线程归还池子，accept 频率高时开销小；
 *   - 池大小设上限（默认 16），并发峰值时有天然的背压，不会把 CPU 打满。
 *
 * 对象归属线程（报告里必须能讲清楚这一点）：
 *   ChatTask 对象本身由主线程 new 出来，所以它作为 QObject 的 affinity 在主线程；
 *   但它的 run() 在线程池线程执行，QTcpSocket 与 m_context 都在 run() 内部创建，
 *   因而属于线程池线程。
 *   => 跨线程通信方式：用 QMetaObject::invokeMethod(m_context, ..., Qt::QueuedConnection)
 *      把"写 socket"这个动作投递到 socket 所在的线程执行，绝不跨线程直接 write()。
 */

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QRunnable>
#include <QString>

class ChatHub;
class QTcpSocket;

class ChatTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    ChatTask(qintptr socketDescriptor, ChatHub *hub, quint64 id, QObject *parent = nullptr);
    ~ChatTask() override;

    /** 线程池中执行：接管 socket、跑本地事件循环收发数据，连接断开后返回 */
    void run() override;

    /** 任意线程可调用：把一帧投递到本连接的写队列 */
    void postMessage(const QByteArray &frame);

    /** 任意线程可调用：请求关闭本连接（例如服务器停止） */
    void requestClose();

    quint64 id() const { return m_id; }
    QString name() const;
    bool isLoggedIn() const;
    QString peerInfo() const;

signals:
    /** 工作线程结束时发出，主线程收到后负责释放对象 */
    void finished(ChatTask *task);

private:
    void processBuffer();
    void handleFrame(const QByteArray &line);
    void sendNow(const QByteArray &frame);
    void broadcastUserList();

    const quint64 m_id;
    const qintptr m_descriptor;
    ChatHub *const m_hub;

    // 以下成员只在工作线程内使用
    QTcpSocket *m_socket = nullptr;
    QObject *m_context = nullptr;
    QByteArray m_buffer;
    QString m_peer;

    mutable QMutex m_mutex;   // 保护跨线程可读的状态
    QString m_name;           // 已登录昵称
    bool m_loggedIn = false;
    bool m_running = false;   // run() 是否仍在执行
};

#endif // CHATTASK_H
