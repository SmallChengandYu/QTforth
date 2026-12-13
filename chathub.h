#ifndef CHATHUB_H
#define CHATHUB_H

/**
 * @file chathub.h
 * @brief 在线用户表 / 消息分发中心（服务器端唯一的跨线程共享对象）
 *
 * 线程模型说明：
 *   服务器主线程  : 只做 QTcpServer::accept，不参与收发；
 *   线程池工作线程: 每个连接一个 ChatTask(QRunnable)，负责读包、组包、解析；
 *   共享数据      : 本类持有的 m_users / m_connections / 消息计数，用 QMutex 保护。
 *
 * 为什么需要锁：3 个以上客户端同时上线、同时说话时，多个工作线程会并发读写
 * 用户表。不加锁最典型的后果是"广播到一半用户被移除"导致漏发，或者迭代 QHash
 * 时另一个线程插入数据直接崩溃。
 */

#include <QByteArray>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QStringList>

class ChatTask;

class ChatHub : public QObject
{
    Q_OBJECT
public:
    explicit ChatHub(QObject *parent = nullptr);
    ~ChatHub() override;

    /** 新连接接入（尚未登录） */
    void addConnection(ChatTask *task);

    /** 登录：昵称查重通过后加入在线表，并返回登录后的完整用户列表 */
    bool login(ChatTask *task, const QString &name, QString *error, QStringList *usersAfter);

    /** 主动退出：从在线表移除（连接仍在，随后由任务自身关闭） */
    bool logout(ChatTask *task, QString *leftName);

    /** 连接结束（正常关闭 / 异常断开）统一清理，返回"仍在线上"的昵称（若无则为空） */
    void removeConnection(ChatTask *task, QString *leftName);

    QStringList users() const;
    int userCount() const;
    int connectionCount() const;
    int messageCount() const;

    /** 向所有已登录用户广播一帧，可排除某个发送者；返回实际投递人数 */
    int broadcast(const QByteArray &frame, ChatTask *except = nullptr);

    /** 向指定昵称投递，成功返回 true（对方不存在返回 false） */
    bool sendTo(const QString &name, const QByteArray &frame);

    /** 统计：成功处理的一条聊天/私聊消息 */
    void countMessage();

    /** 记录一条日志（可在任意线程调用） */
    void log(const QString &text);

signals:
    void logLine(const QString &text);
    void userListChanged(const QStringList &users);
    void statisticsChanged(int connections, int users, int messages);

private:
    /** 以下两个函数要求调用者已持有 m_mutex，返回后由调用者负责解锁再发信号 */
    QStringList usersLocked() const;

    mutable QMutex m_mutex;
    QHash<QString, ChatTask *> m_users;          // 昵称 -> 连接
    QList<ChatTask *> m_connections;             // 所有活动连接（含未登录）
    int m_messages = 0;
};

#endif // CHATHUB_H
