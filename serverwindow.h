#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

/**
 * @file serverwindow.h
 * @brief 服务器界面：启动/停止、运行日志、在线用户、线程池统计
 */

#include <QMainWindow>
#include <QStringList>

class ChatServer;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

class ServerWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

    bool startListening(quint16 port); // 供命令行 --autostart 使用

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onStartStopClicked();
    void onLogLine(const QString &line);
    void onUserListChanged(const QStringList &users);
    void onStatisticsChanged(int connections, int users, int messages, int threads);
    void onRunningChanged(bool running);
    void onClearLog();
    void onSaveLog();

private:
    void buildUi();
    void applyStyle();
    void appendLog(const QString &text, const QString &level);

    ChatServer *m_server = nullptr;

    QSpinBox *m_portBox = nullptr;
    QPushButton *m_startButton = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusLabel = nullptr;

    QListWidget *m_userList = nullptr;
    QLabel *m_userCountLabel = nullptr;
    QPlainTextEdit *m_logView = nullptr;

    QLabel *m_statConnections = nullptr;
    QLabel *m_statThreads = nullptr;
    QLabel *m_statMessages = nullptr;

    QStringList m_rawLog;
    bool m_running = false;
};

#endif // SERVERWINDOW_H
