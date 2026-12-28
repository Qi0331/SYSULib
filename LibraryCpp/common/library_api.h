#pragma once
#include "../ports.h"
#include <QtWidgets>
#include <QtNetwork>
#include <functional>

using Object = QJsonObject;
struct Failure { QString message; };

struct Field {
    QString key, label, value;
    QStringList options, values;
};

/* Synchronous TCP request (used for short modal dialog actions) */
inline Object request(Object data) {
    QTcpSocket socket;
    const QString host = libraryHost();
    const quint16 port = libraryPort();
    socket.connectToHost(host, port);
    if (!socket.waitForConnected(4000))
        throw Failure{QString("连接服务端（%1:%2）失败，请确认主机 LibraryServer 已启动且网络/防火墙畅通。").arg(host).arg(port)};
    socket.write(QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n");
    socket.flush();
    QByteArray reply;
    QElapsedTimer timer;
    timer.start();
    while (!reply.endsWith('\n')) {
        reply += socket.readAll();
        if (reply.endsWith('\n')) break;
        int left = 5000 - int(timer.elapsed());
        if (left <= 0 || !socket.waitForReadyRead(left))
            throw Failure{"服务端未返回完整结果，请刷新后确认操作状态。"};
    }
    auto json = QJsonDocument::fromJson(reply);
    if (!json.isObject()) throw Failure{"无效响应"};
    auto obj = json.object();
    if (obj.contains("error")) throw Failure{obj["error"].toString()};
    return obj;
}

/* Shared form dialog for CRUD operations */
inline bool form(QWidget *parent, QString title, QList<Field> fields, Object &out) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(400);
    QFormLayout layout(&dialog);
    layout.setContentsMargins(28, 24, 28, 24);
    layout.setVerticalSpacing(14);
    auto heading = new QLabel(title);
    heading->setObjectName("heading");
    layout.addRow(heading);
    QMap<QString, QLineEdit*> inputs;
    QMap<QString, QPair<QComboBox*, QStringList>> combos;
    for (auto f : fields) {
        if (!f.options.isEmpty()) {
            auto combo = new QComboBox;
            combo->addItems(f.options);
            if (!f.value.isEmpty()) {
                int i = combo->findText(f.value);
                if (i >= 0) combo->setCurrentIndex(i);
            }
            combos.insert(f.key, {combo, f.values});
            layout.addRow(f.label, combo);
            continue;
        }
        auto input = new QLineEdit(f.value);
        if (f.key == "password" || f.key == "confirm_password" || f.key == "old_password" || f.key == "new_password")
            input->setEchoMode(QLineEdit::Password);
        inputs.insert(f.key, input);
        layout.addRow(f.label, input);
    }
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons.button(QDialogButtonBox::Ok)->setText(out["op"] == "login" ? "登录" : "确定");
    buttons.button(QDialogButtonBox::Cancel)->setText("取消");
    layout.addRow(&buttons);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return false;
    for (auto it = inputs.begin(); it != inputs.end(); ++it) out[it.key()] = it.value()->text();
    for (auto it = combos.begin(); it != combos.end(); ++it) {
        auto combo = it.value().first;
        auto values = it.value().second;
        out[it.key()] = values.isEmpty() ? combo->currentText() : values.value(combo->currentIndex());
    }
    return true;
}

/* Non-blocking async TCP client using Qt signals & slots (never freezes UI) */
class AsyncClient : public QObject {
public:
    explicit AsyncClient(QObject *parent = nullptr) : QObject(parent) {}

    void send(Object payload,
              std::function<void(const Object &)> onOk,
              std::function<void(const QString &)> onErr) {
        auto *sock = new QTcpSocket(this);
        auto *timer = new QTimer(sock);
        timer->setSingleShot(true);
        auto buf = QSharedPointer<QByteArray>::create();
        auto done = QSharedPointer<bool>::create(false);

        auto finishErr = [sock, timer, done, onErr](const QString &msg) {
            if (*done) return;
            *done = true;
            timer->stop();
            sock->abort();
            sock->deleteLater();
            if (onErr) onErr(msg);
        };

        auto finishOk = [sock, timer, done, onOk, onErr](const QByteArray &raw) {
            if (*done) return;
            *done = true;
            timer->stop();
            sock->disconnectFromHost();
            sock->deleteLater();
            auto doc = QJsonDocument::fromJson(raw);
            if (!doc.isObject()) {
                if (onErr) onErr("无效响应");
                return;
            }
            auto obj = doc.object();
            if (obj.contains("error")) {
                if (onErr) onErr(obj["error"].toString());
                return;
            }
            if (onOk) onOk(obj);
        };

        QObject::connect(timer, &QTimer::timeout, sock, [finishErr] {
            finishErr("连接服务端超时，正在检查连接…");
        });
        QObject::connect(sock, &QTcpSocket::connected, sock, [sock, payload] {
            sock->write(QJsonDocument(payload).toJson(QJsonDocument::Compact) + "\n");
            sock->flush();
        });
        QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, finishOk] {
            buf->append(sock->readAll());
            int nl = buf->indexOf('\n');
            if (nl >= 0) finishOk(buf->left(nl));
        });
        QObject::connect(sock, &QTcpSocket::errorOccurred, sock,
                         [sock, done, finishErr](QAbstractSocket::SocketError) {
                             if (*done) return;
                             finishErr("无法连接服务端（" + sock->errorString() + "）");
                         });
        QObject::connect(sock, &QTcpSocket::disconnected, sock, [buf, done, finishOk, finishErr] {
            if (*done) return;
            if (!buf->isEmpty()) finishOk(*buf);
            else finishErr("服务端连接意外中断");
        });

        timer->start(6000);
        sock->connectToHost(libraryHost(), libraryPort());
    }
};

/* Permanent status bar connection light (green = connected, red = disconnected) */
class StatusLight : public QWidget {
    QLabel *dot;
    QLabel *text;
public:
    explicit StatusLight(QWidget *parent = nullptr) : QWidget(parent) {
        setStyleSheet("background:transparent;");
        auto lay = new QHBoxLayout(this);
        lay->setContentsMargins(6, 0, 10, 0);
        lay->setSpacing(6);
        dot = new QLabel("●");
        text = new QLabel("连接中…");
        lay->addWidget(dot);
        lay->addWidget(text);
        setConnected(true);
    }
    void setConnected(bool ok, const QString &detail = {}) {
        if (ok) {
            dot->setStyleSheet("color:#178a5b; font-size:11pt; background:transparent;");
            text->setStyleSheet("color:#24594a; font-size:9pt; background:transparent;");
            text->setText(detail.isEmpty() ? "服务端已连接" : detail);
        } else {
            dot->setStyleSheet("color:#c83226; font-size:11pt; background:transparent;");
            text->setStyleSheet("color:#99261b; font-size:9pt; font-weight:bold; background:transparent;");
            text->setText(detail.isEmpty() ? "服务端连接断开" : detail);
        }
    }
};

/* Top reconnect banner with exponential backoff auto-retry */
class ReconnectBanner : public QFrame {
    QLabel *msgLabel;
    QPushButton *retryBtn;
    QTimer *timer;
    int attempt = 0;
    std::function<void()> retryCallback;
public:
    explicit ReconnectBanner(QWidget *parent = nullptr) : QFrame(parent) {
        setObjectName("connBanner");
        setStyleSheet(
            "QFrame#connBanner { background:#fdf0ee; border-bottom:1px solid #ecc6c0; }"
            "QFrame#connBanner QLabel { background:transparent; color:#99261b; font-size:9.5pt; font-weight:bold; }"
            "QFrame#connBanner QPushButton { background:#b42318; color:#ffffff; border:0; border-radius:6px; padding:4px 14px; font-size:9pt; }"
            "QFrame#connBanner QPushButton:hover { background:#912018; }"
        );
        auto lay = new QHBoxLayout(this);
        lay->setContentsMargins(24, 8, 24, 8);
        msgLabel = new QLabel("服务端连接中断，正在重试…");
        lay->addWidget(msgLabel, 1);
        retryBtn = new QPushButton("立即重连");
        retryBtn->setCursor(Qt::PointingHandCursor);
        lay->addWidget(retryBtn);

        timer = new QTimer(this);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, [this] {
            if (retryCallback) retryCallback();
        });
        connect(retryBtn, &QPushButton::clicked, this, [this] {
            timer->stop();
            if (retryCallback) retryCallback();
        });
        hide();
    }

    void setRetryHandler(std::function<void()> cb) { retryCallback = std::move(cb); }

    void markConnected() {
        attempt = 0;
        timer->stop();
        hide();
    }

    void markDisconnected(const QString &reason) {
        ++attempt;
        static const int delaysSec[] = {2, 4, 8, 15};
        int sec = delaysSec[qMin(attempt - 1, 3)];
        msgLabel->setText(QString("服务端连接中断（%1），%2 秒后自动重试…（第 %3 次）")
                              .arg(reason).arg(sec).arg(attempt));
        show();
        timer->start(sec * 1000);
    }
};
