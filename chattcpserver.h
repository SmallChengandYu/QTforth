#ifndef CHATTCPSEVER_H
#define CHATTCPSEVER_H

/**
 * @file chattcpserver.h
 * @brief 重写 incomingConnection(qintptr)
 *
 * 默认实现会 new 一个 QTcpSocket 放进 pending 队列，主线程再把它"交给"线程池时，
 * 两个 socket 对象持有同一个描述符，谁先析构谁就把连接关掉，非常容易踩坑。
 * 官方 Fortune 示例的做法是重写这个虚函数，直接拿到描述符，由工作线程自己创建
 * QTcpSocket，描述符只有一个主人，不存在双重关闭的问题。
 */

#include <QTcpServer>

class ChatTcpServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit ChatTcpServer(QObject *parent = nullptr);

signals:
    void descriptorReady(qintptr descriptor);

protected:
    void incomingConnection(qintptr socketDescriptor) override;
};

#endif // CHATTCPSEVER_H
