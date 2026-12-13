#include "chattcpserver.h"

ChatTcpServer::ChatTcpServer(QObject *parent)
    : QTcpServer(parent)
{
}

void ChatTcpServer::incomingConnection(qintptr socketDescriptor)
{
    // 不在这里创建 QTcpSocket，直接把描述符交给线程池任务
    emit descriptorReady(socketDescriptor);
}
