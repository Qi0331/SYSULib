#pragma once
#include <QtCore>

namespace csv {

/* Parse RFC-4180 CSV file (supports UTF-8 BOM, quoted fields, escaped "") */
inline QList<QStringList> parseFile(const QString &path, QString *errorOut = nullptr) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = "无法打开文件：" + file.errorString();
        return {};
    }
    QByteArray raw = file.readAll();
    if (raw.startsWith("\xEF\xBB\xBF")) raw.remove(0, 3);
    QString text = QString::fromUtf8(raw);

    QList<QStringList> rows;
    QStringList current;
    QString field;
    bool inQuotes = false;

    for (int i = 0; i < text.size(); ++i) {
        QChar c = text[i];
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    field.append('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(c);
            }
        } else {
            if (c == '"') {
                inQuotes = true;
            } else if (c == ',') {
                current.append(field.trimmed());
                field.clear();
            } else if (c == '\r') {
                continue;
            } else if (c == '\n') {
                current.append(field.trimmed());
                field.clear();
                bool nonEmpty = false;
                for (const auto &s : current) if (!s.isEmpty()) { nonEmpty = true; break; }
                if (nonEmpty) rows.append(current);
                current.clear();
            } else {
                field.append(c);
            }
        }
    }
    if (!field.isEmpty() || !current.isEmpty()) {
        current.append(field.trimmed());
        bool nonEmpty = false;
        for (const auto &s : current) if (!s.isEmpty()) { nonEmpty = true; break; }
        if (nonEmpty) rows.append(current);
    }
    return rows;
}

inline QString escapeCell(const QString &s) {
    bool need = s.contains(',') || s.contains('"') || s.contains('\n') || s.contains('\r');
    if (!need) return s;
    QString out = s;
    out.replace('"', "\"\"");
    return '"' + out + '"';
}

/* Write UTF-8 with BOM so Excel on Windows opens Chinese cleanly */
inline bool writeFile(const QString &path, const QStringList &headers,
                      const QList<QStringList> &rows, QString *errorOut = nullptr) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = "无法写入文件：" + file.errorString();
        return false;
    }
    file.write("\xEF\xBB\xBF", 3);
    auto writeLine = [&](const QStringList &cols) {
        QStringList escaped;
        escaped.reserve(cols.size());
        for (const auto &c : cols) escaped.append(escapeCell(c));
        file.write((escaped.join(',') + "\r\n").toUtf8());
    };
    writeLine(headers);
    for (const auto &r : rows) writeLine(r);
    if (!file.commit()) {
        if (errorOut) *errorOut = "保存文件失败：" + file.errorString();
        return false;
    }
    return true;
}

} // namespace csv
