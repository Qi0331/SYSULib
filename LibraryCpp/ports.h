#pragma once
#include <QtCore>

inline QString portFile() {
    return QCoreApplication::applicationDirPath()+"/library-ports.json";
}

inline quint16 libraryDefaultPort() {
    int port=qEnvironmentVariableIntValue("LIBRARY_PORT");
    if(port>0 && port<=65535) return quint16(port);
    QFile file(portFile());
    if(file.open(QIODevice::ReadOnly))
        port=QJsonDocument::fromJson(file.readAll()).object()["tcp"].toInt();
    return port>0 && port<=65535 ? quint16(port) : 8765;
}

inline QString &libraryHostStore() {
    static QString host = []() {
        auto env = qEnvironmentVariable("LIBRARY_HOST").trimmed();
        return env.isEmpty() ? QStringLiteral("127.0.0.1") : env;
    }();
    return host;
}

inline quint16 &libraryPortStore() {
    static quint16 port = 0;
    return port;
}

inline QString libraryHost() {
    return libraryHostStore();
}

inline quint16 libraryPort() {
    return libraryPortStore() ? libraryPortStore() : libraryDefaultPort();
}

inline bool libraryIsRemote() {
    const auto h = libraryHost().trimmed().toLower();
    return h != "127.0.0.1" && h != "localhost" && h != "::1";
}

inline QString libraryEndpointText() {
    return QString("%1:%2").arg(libraryHost()).arg(libraryPort());
}

inline QString loadSavedEndpoint() {
    auto envHost = qEnvironmentVariable("LIBRARY_HOST").trimmed();
    if (!envHost.isEmpty()) {
        return envHost.contains(':') ? envHost : QString("%1:%2").arg(envHost).arg(libraryDefaultPort());
    }
    QSettings settings("SYSU", "SYSULib");
    auto saved = settings.value("server/endpoint").toString().trimmed();
    if (!saved.isEmpty()) return saved;
    return QString("127.0.0.1:%1").arg(libraryDefaultPort());
}

inline bool applyLibraryEndpoint(const QString &rawInput, QString *errorOut = nullptr) {
    QString text = rawInput.trimmed();
    if (text.startsWith("http://", Qt::CaseInsensitive)) text = text.mid(7);
    else if (text.startsWith("https://", Qt::CaseInsensitive)) text = text.mid(8);
    else if (text.startsWith("tcp://", Qt::CaseInsensitive)) text = text.mid(6);
    int slash = text.indexOf('/');
    if (slash >= 0) text = text.left(slash);
    text = text.trimmed();

    QString host = "127.0.0.1";
    quint16 port = libraryDefaultPort();
    if (!text.isEmpty()) {
        int colon = text.lastIndexOf(':');
        if (colon > 0 && text.indexOf(':') == colon) {
            host = text.left(colon).trimmed();
            bool ok = false;
            int parsed = text.mid(colon + 1).trimmed().toInt(&ok);
            if (!ok || parsed < 1 || parsed > 65535) {
                if (errorOut) *errorOut = "服务器端口无效，请填写 1–65535（默认 8765）。";
                return false;
            }
            port = quint16(parsed);
        } else {
            host = text;
        }
    }
    if (host.isEmpty() || host.contains(' ')) {
        if (errorOut) *errorOut = "服务器地址格式无效，请填写如 127.0.0.1:8765 或 192.168.x.x。";
        return false;
    }
    libraryHostStore() = host;
    libraryPortStore() = port;
    QSettings settings("SYSU", "SYSULib");
    settings.setValue("server/endpoint", QString("%1:%2").arg(host).arg(port));
    return true;
}
