#pragma once
#include <QtCore>

inline QString portFile() {
    return QCoreApplication::applicationDirPath()+"/library-ports.json";
}

inline quint16 libraryPort() {
    int port=qEnvironmentVariableIntValue("LIBRARY_PORT");
    if(port>0 && port<=65535) return quint16(port);
    QFile file(portFile());
    if(file.open(QIODevice::ReadOnly))
        port=QJsonDocument::fromJson(file.readAll()).object()["tcp"].toInt();
    return port>0 && port<=65535 ? quint16(port) : 8765;
}
