#include "protocol.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

namespace chat {

QByteArray encode(const QJsonObject &obj)
{
    QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    data.append('\n'); // 帧结束符，接收端按行切分
    return data;
}

bool decode(const QByteArray &line, Message *msg, QString *error)
{
    if (!msg) {
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error) {
            *error = QStringLiteral("JSON 解析失败: %1").arg(parseError.errorString());
        }
        return false;
    }
    if (!doc.isObject()) {
        if (error) {
            *error = QStringLiteral("JSON 根节点不是对象");
        }
        return false;
    }

    const QJsonObject obj = doc.object();
    const QJsonValue typeValue = obj.value(QStringLiteral("type"));
    if (!typeValue.isString() || typeValue.toString().isEmpty()) {
        if (error) {
            *error = QStringLiteral("缺少 type 字段");
        }
        return false;
    }

    msg->type = typeValue.toString();
    msg->from = obj.value(QStringLiteral("from")).toString();
    if (msg->from.isEmpty()) {
        // login / login_ok 用的是 name 字段，统一映射到 from，两端处理逻辑一致
        msg->from = obj.value(QStringLiteral("name")).toString();
    }
    msg->to = obj.value(QStringLiteral("to")).toString();
    msg->text = obj.value(QStringLiteral("text")).toString();
    msg->time = obj.value(QStringLiteral("time")).toString();
    if (msg->time.isEmpty()) {
        msg->time = nowTime();
    }
    msg->ok = obj.value(QStringLiteral("ok")).toBool(true);

    const QJsonValue usersValue = obj.value(QStringLiteral("users"));
    if (usersValue.isArray()) {
        const QJsonArray arr = usersValue.toArray();
        for (const QJsonValue &v : arr) {
            const QString name = v.toString();
            if (!name.isEmpty()) {
                msg->users.append(name);
            }
        }
    }

    return true;
}

QString nowTime()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
}

bool validateName(const QString &name, QString *error)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        if (error) {
            *error = QStringLiteral("昵称不能为空");
        }
        return false;
    }
    if (trimmed.size() > kMaxNameLength) {
        if (error) {
            *error = QStringLiteral("昵称最长 %1 个字符").arg(kMaxNameLength);
        }
        return false;
    }
    for (const QChar &c : trimmed) {
        if (c.isSpace() || c.isNull() || c.category() == QChar::Other_Control) {
            if (error) {
                *error = QStringLiteral("昵称不能包含空格或控制字符");
            }
            return false;
        }
    }
    return true;
}

// ---------- 客户端 -> 服务器 ----------

QByteArray login(const QString &name)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Login);
    obj.insert(QStringLiteral("name"), name.trimmed());
    return encode(obj);
}

QByteArray chatText(const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Chat);
    obj.insert(QStringLiteral("text"), text);
    return encode(obj);
}

QByteArray privateText(const QString &to, const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Private);
    obj.insert(QStringLiteral("to"), to);
    obj.insert(QStringLiteral("text"), text);
    return encode(obj);
}

QByteArray logout()
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Logout);
    return encode(obj);
}

QByteArray ping()
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Ping);
    return encode(obj);
}

// ---------- 服务器 -> 客户端 ----------

QByteArray loginOk(const QString &name, const QStringList &users)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::LoginOk);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("users"), QJsonArray::fromStringList(users));
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

QByteArray loginFail(const QString &reason)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::LoginFail);
    obj.insert(QStringLiteral("text"), reason);
    return encode(obj);
}

QByteArray userList(const QStringList &users)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::UserList);
    obj.insert(QStringLiteral("users"), QJsonArray::fromStringList(users));
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

QByteArray chatMessage(const QString &from, const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Chat);
    obj.insert(QStringLiteral("from"), from);
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

QByteArray privateMessage(const QString &from, const QString &to, const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Private);
    obj.insert(QStringLiteral("from"), from);
    obj.insert(QStringLiteral("to"), to);
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

QByteArray systemText(const QString &text)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::System);
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

QByteArray errorText(const QString &reason)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Error);
    obj.insert(QStringLiteral("text"), reason);
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

QByteArray pong()
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), msgType::Pong);
    obj.insert(QStringLiteral("time"), nowTime());
    return encode(obj);
}

} // namespace chat
