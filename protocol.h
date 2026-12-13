#ifndef CHAT_PROTOCOL_H
#define CHAT_PROTOCOL_H

/**
 * @file protocol.h
 * @brief 聊天室应用层协议（服务器 / 客户端共用）
 *
 * 传输层：一条 TCP 连接上按行传输 UTF-8 JSON（NDJSON），'\n' 为帧结束符。
 * 这样做的原因：
 *   1. TCP 是字节流，粘包/拆包必须自己处理，用 '\n' 分帧最简单可靠；
 *   2. JSON 自带字段名，后续加字段（例如头像、文件）不影响老版本解析。
 *
 * 帧格式一览（全部为单行 JSON）：
 *   客户端 -> 服务器
 *     {"type":"login",  "name":"alice"}
 *     {"type":"chat",   "text":"hello"}
 *     {"type":"private","to":"bob","text":"hi"}
 *     {"type":"logout"}
 *     {"type":"ping"}
 *   服务器 -> 客户端
 *     {"type":"login_ok",  "name":"alice","users":["alice","bob"]}
 *     {"type":"login_fail","text":"昵称已被占用"}
 *     {"type":"userlist",  "users":["alice","bob"]}
 *     {"type":"chat",      "from":"alice","text":"hello","time":"21:10:03"}
 *     {"type":"private",   "from":"alice","to":"bob","text":"hi","time":"21:10:05"}
 *     {"type":"system",    "text":"alice 进入聊天室","time":"21:10:01"}
 *     {"type":"error",     "text":"未登录，无法发送消息"}
 *     {"type":"pong"}
 */

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace chat {

/// 帧最大长度，超过即认为对端异常（防止恶意超大帧把内存吃满）
constexpr int kMaxFrameSize = 64 * 1024;
/// 昵称最大长度
constexpr int kMaxNameLength = 24;
/// 单条消息最大长度
constexpr int kMaxTextLength = 2000;

namespace msgType {
const QString Login     = QStringLiteral("login");
const QString Chat      = QStringLiteral("chat");
const QString Private   = QStringLiteral("private");
const QString Logout    = QStringLiteral("logout");
const QString Ping      = QStringLiteral("ping");

const QString LoginOk   = QStringLiteral("login_ok");
const QString LoginFail = QStringLiteral("login_fail");
const QString UserList  = QStringLiteral("userlist");
const QString System    = QStringLiteral("system");
const QString Error     = QStringLiteral("error");
const QString Pong      = QStringLiteral("pong");
} // namespace msgType

/// 解析后的消息（两端共用的视图结构，只保留协议字段）
struct Message
{
    QString type;
    QString from;
    QString to;
    QString text;
    QString time;
    QStringList users;
    bool ok = true;
};

/** 把 JSON 对象编码成一帧（追加结束符 '\n'） */
QByteArray encode(const QJsonObject &obj);

/** 解析一行 JSON，失败时通过 error 返回原因 */
bool decode(const QByteArray &line, Message *msg, QString *error);

/** 当前本地时间字符串 HH:mm:ss */
QString nowTime();

/** 昵称合法性检查（非空、长度受限、不含空白与控制字符） */
bool validateName(const QString &name, QString *error);

// ---- 客户端 -> 服务器 ----
QByteArray login(const QString &name);
QByteArray chatText(const QString &text);
QByteArray privateText(const QString &to, const QString &text);
QByteArray logout();
QByteArray ping();

// ---- 服务器 -> 客户端 ----
QByteArray loginOk(const QString &name, const QStringList &users);
QByteArray loginFail(const QString &reason);
QByteArray userList(const QStringList &users);
QByteArray chatMessage(const QString &from, const QString &text);
QByteArray privateMessage(const QString &from, const QString &to, const QString &text);
QByteArray systemText(const QString &text);
QByteArray errorText(const QString &reason);
QByteArray pong();

} // namespace chat

#endif // CHAT_PROTOCOL_H
