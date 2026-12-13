#include "serverwindow.h"

#include "chatserver.h"
#include "protocol.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QStyle>
#include <QSplitter>
#include <QTextStream>
#include <QVBoxLayout>

namespace {

QFrame *makeCard(QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    return card;
}

QLabel *makeCaption(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("caption"));
    return label;
}

} // namespace

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_server(new ChatServer(this))
{
    buildUi();
    applyStyle();

    connect(m_server, &ChatServer::logLine, this, &ServerWindow::onLogLine);
    connect(m_server, &ChatServer::userListChanged, this, &ServerWindow::onUserListChanged);
    connect(m_server, &ChatServer::statisticsChanged, this, &ServerWindow::onStatisticsChanged);
    connect(m_server, &ChatServer::runningChanged, this, &ServerWindow::onRunningChanged);

    onStatisticsChanged(0, 0, 0, 0);
    onRunningChanged(false);
}

ServerWindow::~ServerWindow() = default;

void ServerWindow::buildUi()
{
    setWindowTitle(QStringLiteral("聊天室服务器 - 实验4 多线程程序设计"));
    resize(980, 640);

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("central"));
    setCentralWidget(central);

    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    // ---------- 顶部：启动控制条 ----------
    QFrame *header = makeCard(central);
    header->setObjectName(QStringLiteral("card"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(16, 12, 16, 12);
    headerLayout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("聊天室服务器"), header);
    title->setObjectName(QStringLiteral("title"));
    headerLayout->addWidget(title);

    headerLayout->addSpacing(12);
    m_statusDot = new QLabel(header);
    m_statusDot->setObjectName(QStringLiteral("statusDot"));
    m_statusDot->setFixedSize(10, 10);
    headerLayout->addWidget(m_statusDot);

    m_statusLabel = new QLabel(QStringLiteral("未启动"), header);
    m_statusLabel->setObjectName(QStringLiteral("statusText"));
    headerLayout->addWidget(m_statusLabel);

    headerLayout->addStretch(1);

    headerLayout->addWidget(makeCaption(QStringLiteral("监听端口"), header));
    m_portBox = new QSpinBox(header);
    m_portBox->setRange(1024, 65535);
    m_portBox->setValue(8888);
    m_portBox->setFixedWidth(96);
    headerLayout->addWidget(m_portBox);

    m_startButton = new QPushButton(QStringLiteral("启动服务"), header);
    m_startButton->setObjectName(QStringLiteral("primaryButton"));
    m_startButton->setMinimumWidth(112);
    headerLayout->addWidget(m_startButton);

    root->addWidget(header);

    // ---------- 主体：日志 + 在线用户 ----------
    auto *splitter = new QSplitter(Qt::Horizontal, central);
    splitter->setChildrenCollapsible(false);

    QFrame *logCard = makeCard(splitter);
    auto *logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(14, 12, 14, 12);
    logLayout->setSpacing(8);
    auto *logTitle = new QLabel(QStringLiteral("运行日志"), logCard);
    logTitle->setObjectName(QStringLiteral("sectionTitle"));
    logLayout->addWidget(logTitle);

    m_logView = new QPlainTextEdit(logCard);
    m_logView->setReadOnly(true);
    m_logView->setObjectName(QStringLiteral("logView"));
    m_logView->setMaximumBlockCount(3000);
    m_logView->setPlaceholderText(QStringLiteral("服务器启动后，连接、登录、消息、断开都会记录在这里"));
    logLayout->addWidget(m_logView, 1);

    auto *logButtons = new QHBoxLayout();
    logButtons->addStretch(1);
    auto *clearButton = new QPushButton(QStringLiteral("清空日志"), logCard);
    auto *saveButton = new QPushButton(QStringLiteral("保存日志"), logCard);
    logButtons->addWidget(clearButton);
    logButtons->addWidget(saveButton);
    logLayout->addLayout(logButtons);
    splitter->addWidget(logCard);

    QFrame *userCard = makeCard(splitter);
    auto *userLayout = new QVBoxLayout(userCard);
    userLayout->setContentsMargins(14, 12, 14, 12);
    userLayout->setSpacing(8);

    auto *userHeader = new QHBoxLayout();
    auto *userTitle = new QLabel(QStringLiteral("在线用户"), userCard);
    userTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_userCountLabel = new QLabel(QStringLiteral("0 人"), userCard);
    m_userCountLabel->setObjectName(QStringLiteral("caption"));
    userHeader->addWidget(userTitle);
    userHeader->addStretch(1);
    userHeader->addWidget(m_userCountLabel);
    userLayout->addLayout(userHeader);

    m_userList = new QListWidget(userCard);
    m_userList->setObjectName(QStringLiteral("userList"));
    m_userList->setAlternatingRowColors(true);
    userLayout->addWidget(m_userList, 1);

    auto *statTitle = new QLabel(QStringLiteral("线程池 / 统计"), userCard);
    statTitle->setObjectName(QStringLiteral("sectionTitle"));
    userLayout->addWidget(statTitle);

    auto *statBox = new QVBoxLayout();
    statBox->setSpacing(4);
    m_statConnections = new QLabel(userCard);
    m_statThreads = new QLabel(userCard);
    m_statMessages = new QLabel(userCard);
    for (QLabel *label : {m_statConnections, m_statThreads, m_statMessages}) {
        label->setObjectName(QStringLiteral("statLine"));
        statBox->addWidget(label);
    }
    userLayout->addLayout(statBox);

    splitter->addWidget(userCard);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({600, 340});

    root->addWidget(splitter, 1);

    connect(m_startButton, &QPushButton::clicked, this, &ServerWindow::onStartStopClicked);
    connect(clearButton, &QPushButton::clicked, this, &ServerWindow::onClearLog);
    connect(saveButton, &QPushButton::clicked, this, &ServerWindow::onSaveLog);
}

void ServerWindow::applyStyle()
{
    setStyleSheet(QStringLiteral(R"(
        QWidget#central { background: #f4f6fb; }
        QFrame#card {
            background: #ffffff;
            border: 1px solid #e2e8f2;
            border-radius: 10px;
        }
        QLabel#title { font-size: 17px; font-weight: 600; color: #1f2d3d; }
        QLabel#sectionTitle { font-size: 13px; font-weight: 600; color: #3b4a5a; }
        QLabel#caption { color: #7b8794; font-size: 12px; }
        QLabel#statusText { color: #51606f; font-size: 12px; }
        QLabel#statLine { color: #51606f; font-size: 12px; font-family: "Consolas","Microsoft YaHei"; }
        QLabel#statusDot { border-radius: 5px; background: #b6bfc9; }
        QLabel#statusDot[running="true"] { background: #22a06b; }
        QPushButton {
            background: #ffffff;
            border: 1px solid #cfd8e3;
            border-radius: 6px;
            padding: 6px 14px;
            color: #2c3a49;
        }
        QPushButton:hover { border-color: #7aa7e0; color: #1c64b8; }
        QPushButton:disabled { color: #aab4c0; border-color: #e2e8f2; }
        QPushButton#primaryButton {
            background: #1f7ae0;
            border: 1px solid #1f7ae0;
            color: #ffffff;
            font-weight: 600;
        }
        QPushButton#primaryButton:hover { background: #1868c4; }
        QPushButton#primaryButton[running="true"] {
            background: #ffffff; color: #d64545; border: 1px solid #f0b7b7;
        }
        QPlainTextEdit#logView {
            background: #0f1b2b;
            color: #d7e2ee;
            border: 1px solid #0f1b2b;
            border-radius: 8px;
            font-family: "Consolas","Microsoft YaHei";
            font-size: 12px;
            padding: 8px;
        }
        QListWidget#userList {
            background: #fbfcfe;
            border: 1px solid #e2e8f2;
            border-radius: 8px;
            font-size: 13px;
        }
        QListWidget#userList::item { padding: 6px 8px; }
        QSpinBox {
            background: #ffffff; border: 1px solid #cfd8e3;
            border-radius: 6px; padding: 4px 6px;
        }
        QSplitter::handle { background: transparent; width: 10px; }
    )"));
}

bool ServerWindow::startListening(quint16 port)
{
    m_portBox->setValue(port);
    QString error;
    if (!m_server->start(port, &error)) {
        QMessageBox::warning(this, QStringLiteral("启动失败"),
                             QStringLiteral("无法监听端口 %1：\n%2").arg(port).arg(error));
        return false;
    }
    return true;
}

void ServerWindow::onStartStopClicked()
{
    if (m_server->isRunning()) {
        m_server->stop();
        return;
    }
    QString error;
    if (!m_server->start(static_cast<quint16>(m_portBox->value()), &error)) {
        QMessageBox::warning(this, QStringLiteral("启动失败"),
                             QStringLiteral("端口 %1 无法监听：\n%2")
                                 .arg(m_portBox->value())
                                 .arg(error));
    }
}

void ServerWindow::onRunningChanged(bool running)
{
    m_running = running;
    m_portBox->setEnabled(!running);
    m_startButton->setText(running ? QStringLiteral("停止服务") : QStringLiteral("启动服务"));
    m_startButton->setProperty("running", running);
    m_statusDot->setProperty("running", running);
    if (running) {
        m_statusLabel->setText(QStringLiteral("监听中 · 0.0.0.0:%1")
                                   .arg(m_server->port()));
    } else {
        m_statusLabel->setText(QStringLiteral("未启动"));
    }
    // 动态属性变化后必须重新应用样式，否则状态点颜色不变
    m_statusDot->style()->unpolish(m_statusDot);
    m_statusDot->style()->polish(m_statusDot);
    m_startButton->style()->unpolish(m_startButton);
    m_startButton->style()->polish(m_startButton);
}

void ServerWindow::onLogLine(const QString &line)
{
    QString level = QStringLiteral("info");
    if (line.contains(QStringLiteral("[ERROR]"))) {
        level = QStringLiteral("error");
    } else if (line.contains(QStringLiteral("[WARN]"))) {
        level = QStringLiteral("warn");
    } else if (line.contains(QStringLiteral("[JOIN]"))) {
        level = QStringLiteral("join");
    } else if (line.contains(QStringLiteral("[QUIT]")) || line.contains(QStringLiteral("[LEAVE]"))) {
        level = QStringLiteral("quit");
    }
    appendLog(line, level);
}

void ServerWindow::appendLog(const QString &text, const QString &level)
{
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    m_rawLog.append(QStringLiteral("[%1] %2").arg(stamp, text));

    QString color = QStringLiteral("#d7e2ee");
    if (level == QStringLiteral("error")) {
        color = QStringLiteral("#ff8b8b");
    } else if (level == QStringLiteral("warn")) {
        color = QStringLiteral("#ffcc66");
    } else if (level == QStringLiteral("join")) {
        color = QStringLiteral("#6ee7a8");
    } else if (level == QStringLiteral("quit")) {
        color = QStringLiteral("#8fb7ff");
    }

    m_logView->appendHtml(QStringLiteral("<span style='color:#7f8ea3'>[%1]</span> "
                                         "<span style='color:%2'>%3</span>")
                              .arg(stamp, color, text.toHtmlEscaped()));
    m_logView->verticalScrollBar()->setValue(m_logView->verticalScrollBar()->maximum());
}

void ServerWindow::onUserListChanged(const QStringList &users)
{
    m_userList->clear();
    m_userList->addItems(users);
    m_userCountLabel->setText(QStringLiteral("%1 人").arg(users.size()));
}

void ServerWindow::onStatisticsChanged(int connections, int users, int messages, int threads)
{
    Q_UNUSED(users)
    m_statConnections->setText(QStringLiteral("TCP 连接数      : %1").arg(connections));
    m_statThreads->setText(QStringLiteral("活跃工作线程    : %1 / %2")
                               .arg(threads)
                               .arg(m_server->poolSize()));
    m_statMessages->setText(QStringLiteral("累计转发消息    : %1").arg(messages));
}

void ServerWindow::onClearLog()
{
    m_logView->clear();
    m_rawLog.clear();
}

void ServerWindow::onSaveLog()
{
    const QString defaultName = QStringLiteral("server-log-%1.txt")
                                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("保存日志"),
                                                     defaultName, QStringLiteral("文本文件 (*.txt)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), file.errorString());
        return;
    }
    QTextStream out(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    out << m_rawLog.join(QStringLiteral("\n")) << "\n";
    file.close();
    appendLog(QStringLiteral("[INFO] 日志已保存到 %1").arg(path), QStringLiteral("info"));
}

void ServerWindow::closeEvent(QCloseEvent *event)
{
    if (m_server->isRunning()) {
        const auto answer = QMessageBox::question(
            this, QStringLiteral("退出"),
            QStringLiteral("服务器正在运行，退出会断开所有客户端，确定退出吗？"));
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        m_server->stop();
    }
    event->accept();
}
