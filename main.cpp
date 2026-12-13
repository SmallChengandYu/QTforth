#include "chatserver.h"
#include "protocol.h"
#include "serverwindow.h"

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QTextStream>
#include <QTimer>

#include <csignal>
#include <cstdio>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

volatile std::sig_atomic_t g_stopRequested = 0;

void onSignal(int)
{
    g_stopRequested = 1;
}

struct Options
{
    bool console = false;      // 无界面调试模式（自动化测试用）
    bool autostart = false;    // 界面模式启动后立即监听
    quint16 port = 8888;
    QString logPath;
};

Options parseOptions(int argc, char *argv[])
{
    // 注意：QCoreApplication 实例创建之前 arguments() 只有程序名，
    // 所以先解析 argc/argv（命令行参数决定要不要进入无界面模式）
    QStringList args;
    for (int i = 0; i < argc; ++i) {
        args.append(QString::fromLocal8Bit(argv[i]));
    }

    Options opt;
    for (int i = 1; i < args.size(); ++i) {
        const QString arg = args.at(i);
        if (arg == QStringLiteral("--console")) {
            opt.console = true;
        } else if (arg == QStringLiteral("--autostart")) {
            opt.autostart = true;
        } else if (arg == QStringLiteral("--port") && i + 1 < args.size()) {
            opt.port = static_cast<quint16>(args.at(++i).toUShort());
        } else if (arg == QStringLiteral("--log") && i + 1 < args.size()) {
            opt.logPath = args.at(++i);
        }
    }
    return opt;
}

/** 控制台模式：把服务器日志按行打到 stdout，便于脚本断言与并发测试 */
class ConsoleLogger
{
public:
    explicit ConsoleLogger(const QString &path)
    {
        if (!path.isEmpty()) {
            m_file.setFileName(path);
            m_file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append);
        }
    }

    void writeLine(const QString &line)
    {
        const QString stamped = QStringLiteral("[%1] %2")
                                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), line);
        const QByteArray utf8 = stamped.toUtf8() + '\n';
        std::fwrite(utf8.constData(), 1, static_cast<size_t>(utf8.size()), stdout);
        std::fflush(stdout);
        if (m_file.isOpen()) {
            m_file.write(utf8);
            m_file.flush();
        }
    }

private:
    QFile m_file;
};

int runConsole(int argc, char *argv[], const Options &opt)
{
#ifdef Q_OS_WIN
    SetConsoleOutputCP(CP_UTF8); // 让中文日志在 Windows 控制台不乱码
#endif
    QCoreApplication app(argc, argv);
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    ConsoleLogger logger(opt.logPath);
    ChatServer server;

    QObject::connect(&server, &ChatServer::logLine, &server,
                     [&logger](const QString &line) { logger.writeLine(line); });
    QObject::connect(&server, &ChatServer::userListChanged, &server, [&logger](const QStringList &users) {
        logger.writeLine(QStringLiteral("[USERS] %1").arg(users.join(QLatin1Char(','))));
    });
    QObject::connect(&server, &ChatServer::statisticsChanged, &server,
                     [&logger](int connections, int users, int messages, int threads) {
                         logger.writeLine(QStringLiteral("[STAT] conns=%1 users=%2 msgs=%3 threads=%4")
                                              .arg(connections)
                                              .arg(users)
                                              .arg(messages)
                                              .arg(threads));
                     });

    QString error;
    if (!server.start(opt.port, &error)) {
        logger.writeLine(QStringLiteral("[FATAL] 启动失败：%1").arg(error));
        return 1;
    }

    // 退出信号轮询（Windows 下 Ctrl+C 只置标记，主线程负责优雅退出）
    QTimer watchdog;
    watchdog.setInterval(200);
    QObject::connect(&watchdog, &QTimer::timeout, &app, [&server]() {
        if (g_stopRequested) {
            server.stop();
            QCoreApplication::quit();
        }
    });
    watchdog.start();

    return app.exec();
}

} // namespace

int main(int argc, char *argv[])
{
    const Options opt = parseOptions(argc, argv);

    if (opt.console) {
        return runConsole(argc, argv, opt);
    }

    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("Fusion"));

    ServerWindow window;
    window.show();
    if (opt.autostart) {
        window.startListening(opt.port);
    }
    return app.exec();
}
