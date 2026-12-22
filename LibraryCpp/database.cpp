#include "database.h"

QSqlQuery query(const QString &sql, const QVariantList &args) {
    QSqlQuery q;
    if (!q.prepare(sql)) throw Failure{q.lastError().text()};
    for (const auto &value : args) q.addBindValue(value);
    if (!q.exec()) throw Failure{q.lastError().text()};
    return q;
}

QVariant first(const QString &sql, const QVariantList &args) {
    auto q = query(sql,args);
    return q.next() ? q.value(0) : QVariant{};
}

Array rows(const QString &sql, const QVariantList &args) {
    auto q = query(sql,args);
    Array result;
    while (q.next()) {
        Array row;
        for (int i=0; i<q.record().count(); ++i) {
            auto v=q.value(i);
            if (v.isNull()) row.append(QJsonValue::Null);
            else if (v.typeId()==QMetaType::QDateTime) row.append(v.toDateTime().toString("yyyy-MM-dd HH:mm"));
            else row.append(QJsonValue::fromVariant(v));
        }
        result.append(row);
    }
    return result;
}

QString field(const Object &p, QString key, int max) {
    auto s=p.value(key).toString().trimmed();
    if(s.isEmpty() || s.size()>max) throw Failure{"请检查字段："+key};
    return s;
}

QString optional(const Object &p, QString key, int max, QString fallback) {
    auto s=p.value(key).toString().trimmed();
    return s.isEmpty() || s.size()>max ? fallback : s;
}

int number(const Object &p, QString key, int max, int min) {
    bool ok=false;
    int n=p.value(key).toVariant().toString().toInt(&ok);
    if(!ok || n<min || n>max) throw Failure{"无效数值："+key};
    return n;
}
