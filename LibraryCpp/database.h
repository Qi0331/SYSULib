#pragma once
#include <QtCore>
#include <QtSql>

using Object = QJsonObject;
using Array = QJsonArray;
struct Failure { QString message; };

QSqlQuery query(const QString &sql, const QVariantList &args = {});
QVariant first(const QString &sql, const QVariantList &args = {});
Array rows(const QString &sql, const QVariantList &args = {});
QString field(const Object &p, QString key, int max);
QString optional(const Object &p, QString key, int max, QString fallback = {});
int number(const Object &p, QString key, int max=INT_MAX, int min=1);
