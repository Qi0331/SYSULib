#include "insights.h"
#include <QtCore>
#include <QtNetwork>
#include <QtSql>
#include <QPasswordDigestor>
#include <stdexcept>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "circulation.h"
#include "ports.h"

QByteArray digest(const QString &password,QByteArray salt) {
    return salt.toHex()+QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,password.toUtf8(),salt,300000,32).toHex();
}

void createUser(const QString &name,const QString &password,const QString &role,int typeId=1) {
    query("INSERT INTO users(name,password_hash,role,type_id) VALUES(?,?,?,?)",
          {name,QString::fromLatin1(digest(password,QUuid::createUuid().toRfc4122())),role,typeId});
}

void ensureSchema();

void initialize() {
    QFile file(":/schema.sql");
    if(!file.open(QIODevice::ReadOnly)) {
        file.setFileName("schema.sql");
        if(!file.open(QIODevice::ReadOnly)) throw Failure{"找不到建库脚本：请把 schema.sql 放在程序同目录"};
    }
    for(auto sql:QString::fromUtf8(file.readAll()).split(';',Qt::SkipEmptyParts))
        if(!sql.trimmed().isEmpty()) {
            QSqlQuery q;
            if(!q.exec(sql.trimmed())) throw Failure{q.lastError().text()};
        }
    ensureSchema();
    auto db=QSqlDatabase::database();
    if(!db.transaction()) throw Failure{db.lastError().text()};
    QStringList accounts;
    for(const auto &name:QStringList{"admin","reader1","reader2","reader3"}) {
        if(first("SELECT id FROM users WHERE name=?",{name}).isValid()) continue;
        auto pass=QUuid::createUuid().toString(QUuid::Id128).left(16);
        createUser(name,pass,name=="admin"?"admin":"reader");
        accounts << name+"  "+pass;
    }
    auto demoBook=first("SELECT id FROM books WHERE isbn='DEMO-001' AND active=1");
    if(demoBook.isValid() && !first("SELECT id FROM copies WHERE book=? LIMIT 1",{demoBook}).isValid())
        query("INSERT INTO copies(book) VALUES(?),(?)",{demoBook,demoBook});
    expandCatalog();
    if(!db.commit()) throw Failure{db.lastError().text()};
    QTextStream(stdout) << accounts.join('\n') << Qt::endl;
}

struct Session {int reader; bool admin; qint64 until; QString name;};
QHash<QString,Session> sessions;
struct LoginAttempt {int fails=0; qint64 lockUntil=0;};
QHash<QString,LoginAttempt> loginAttempts;
quint64 g_dataVersion = 1;
QHash<QString,qint64> g_recentSearchHits;

static bool allowHitTrack(const QString &key, qint64 windowSec = 15) {
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (g_recentSearchHits.size() > 2000) {
        g_recentSearchHits.removeIf([now, windowSec](auto it) { return now - it.value() > windowSec; });
    }
    auto it = g_recentSearchHits.find(key);
    if (it != g_recentSearchHits.end() && now - it.value() < windowSec) return false;
    g_recentSearchHits.insert(key, now);
    return true;
}

void writeAudit(int uid, const QString &uname, const QString &op, const QString &target, const QString &detail={}) {
    query("INSERT INTO audit_log(user_id,username,op,target,detail) VALUES(?,?,?,?,?)",
          {uid>0?QVariant(uid):QVariant(), uname, op, target.left(128), detail.left(255)});
}

void assignMissingBarcodes() {
    query("UPDATE copies SET barcode=CONCAT('SYSU-', LPAD(id, 4, '0')) WHERE barcode IS NULL OR barcode=''");
}

void resetUserPassword() {
    auto name=qEnvironmentVariable("LIB_RESET_USER").trimmed();
    auto pass=qEnvironmentVariable("LIB_RESET_PASSWORD");
    if(name.isEmpty() || name.size()>64)
        throw Failure{"用户名无效（需 1-64 个字符）"};
    if(pass.isEmpty() || pass.trimmed()!=pass || pass.size()>128)
        throw Failure{"密码无效（需 1-128 个字符，且首尾不能有空格）"};
    auto uid=first("SELECT id FROM users WHERE name=?",{name});
    if(!uid.isValid())
        throw Failure{QString("未找到账号：%1").arg(name)};
    auto hash=QString::fromLatin1(digest(pass,QUuid::createUuid().toRfc4122()));
    query("UPDATE users SET password_hash=? WHERE id=?",{hash,uid});
    writeAudit(uid.toInt(),name,"reset_password",name,"命令行重置密码");
    QTextStream(stdout) << "Password updated for " << name << ". You can now sign in." << Qt::endl;
}

Object execute(const Object &p) {
    auto op=p["op"].toString();
    if(op=="login") {
        auto uname=field(p,"name",64);
        auto key=uname.toLower();
        auto now=QDateTime::currentSecsSinceEpoch();
        auto &attempt=loginAttempts[key];
        if(attempt.lockUntil>now)
            throw Failure{QString("登录失败次数过多，请 %1 秒后再试").arg(attempt.lockUntil-now)};
        auto q=query("SELECT id,password_hash,role,name FROM users WHERE name=? AND active=1",{uname});
        if(!q.next() || digest(field(p,"password",128),QByteArray::fromHex(q.value(1).toByteArray().left(32)))!=q.value(1).toByteArray()) {
            attempt.fails++;
            if(attempt.fails>=5) {
                attempt.fails=0;
                attempt.lockUntil=now+60;
                throw Failure{"登录失败次数过多，账号已暂时锁定 60 秒"};
            }
            throw Failure{QString("账号或密码错误（还可重试 %1 次）").arg(5-attempt.fails)};
        }
        loginAttempts.remove(key);
        auto token=QUuid::createUuid().toString(QUuid::Id128);
        bool admin=q.value(2).toString()=="admin";
        sessions.removeIf([now](auto it){return it.value().until<=now;});
        sessions.insert(token,{q.value(0).toInt(),admin,now+28800,q.value(3).toString()});
        return {{"token",token},{"admin",admin},{"name",q.value(3).toString()},{"id",q.value(0).toInt()}};
    }
    auto session=sessions.value(p["token"].toString(),{0,false,0});
    if(session.until<=QDateTime::currentSecsSinceEpoch()) throw Failure{"请重新登录"};
    int user=session.reader;
    if(op=="version") {
        return {{"version", qint64(g_dataVersion)}};
    }
    if(op=="track") {
        bool changed=false;
        int bookId=p.value("bookId").toInt();
        if(bookId>0 && allowHitTrack(QString("b:%1:%2").arg(user).arg(bookId))) {
            if(query("UPDATE books SET search_hits=search_hits+1 WHERE id=?",{bookId}).numRowsAffected()>0)
                changed=true;
        }
        QString kw=p.value("keyword").toString().trimmed().left(120);
        if(!kw.isEmpty() && allowHitTrack(QString("k:%1:%2").arg(user).arg(kw.toLower()), 10)) {
            int resCount=qMax(0,p.value("resultCount").toInt());
            query("INSERT INTO search_logs(user_id,keyword,result_count) VALUES(?,?,?)",{user,kw,resCount});
            auto ids=p.value("matchedIds").toArray();
            int limit=qMin(5,int(ids.size()));
            for(int i=0;i<limit;++i) {
                int mid=ids[i].toInt();
                if(mid>0 && allowHitTrack(QString("b:%1:%2").arg(user).arg(mid)))
                    query("UPDATE books SET search_hits=search_hits+1 WHERE id=?",{mid});
            }
            changed=true;
        }
        if(changed) ++g_dataVersion;
        return {{"ok",true},{"version",qint64(g_dataVersion)}};
    }
    if(op=="changepwd") {
        auto oldPass=p.value("old_password").toString();
        auto newPass=p.value("new_password").toString();
        if(oldPass.isEmpty() || newPass.isEmpty() || newPass.trimmed()!=newPass || newPass.size()>128)
            throw Failure{"密码需为 1–128 个字符，且首尾不能有空格"};
        auto q=query("SELECT password_hash FROM users WHERE id=? AND active=1",{user});
        if(!q.next() || digest(oldPass,QByteArray::fromHex(q.value(0).toByteArray().left(32)))!=q.value(0).toByteArray())
            throw Failure{"原密码不正确"};
        auto hash=QString::fromLatin1(digest(newPass,QUuid::createUuid().toRfc4122()));
        query("UPDATE users SET password_hash=? WHERE id=?",{hash,user});
        writeAudit(user,session.name,"changepwd",session.name,"自助修改密码");
        ++g_dataVersion;
        return {{"ok",true}};
    }
    auto rules=rows("SELECT max_books,days,renew_count,renew_days,hold_hours FROM rules WHERE id=1 FOR UPDATE");
    if(rules.isEmpty()) throw Failure{"请先初始化数据库"};
    if(!session.admin && !first("SELECT active FROM users WHERE id=?",{user}).toBool())
        throw Failure{"账号已停用"};
    auto r=rules.first().toArray();
    allocate();
    if(op=="view") {
        Object out{{"rules",r},{"version",qint64(g_dataVersion)}};
        out["books"]=rows("SELECT b.id,b.isbn,b.title,b.author,COUNT(c.id),COUNT(CASE WHEN c.status='available' AND l.id IS NULL AND h.id IS NULL THEN c.id END),b.category,b.publisher,b.pub_year,b.active,COALESCE(b.search_hits,0) FROM books b LEFT JOIN copies c ON c.book=b.id LEFT JOIN loans l ON l.active_copy=c.id LEFT JOIN holds h ON h.copy=c.id GROUP BY b.id ORDER BY b.active DESC,b.id");
        QString filter=session.admin?"":" WHERE u.id=?";
        QVariantList args=session.admin?QVariantList{}:QVariantList{user};
        out["loans"]=rows(
            "SELECT l.id,u.name,b.title,c.id,DATE_FORMAT(l.borrowed,'%Y-%m-%d %H:%i'),"
            "DATE_FORMAT(l.due,'%Y-%m-%d %H:%i'),DATE_FORMAT(l.returned,'%Y-%m-%d %H:%i'),l.renewals,"
            "CASE WHEN l.returned IS NOT NULL THEN '已归还' WHEN l.due<NOW() THEN '已逾期' WHEN l.due<=TIMESTAMPADD(DAY,3,NOW()) THEN '即将到期' ELSE '借阅中' END,"
            "IF(l.returned IS NULL, GREATEST(DATEDIFF(NOW(),l.due),0)*rt.fine_per_day, l.fine),"
            "b.id,l.fine_paid,DATE_FORMAT(l.paid_at,'%Y-%m-%d %H:%i') "
            "FROM loans l JOIN copies c ON c.id=l.copy JOIN books b ON b.id=c.book "
            "JOIN users u ON u.id=l.reader JOIN reader_types rt ON rt.id=u.type_id"
            +filter+" ORDER BY (l.returned IS NULL) DESC, l.id DESC LIMIT 200",args);
        out["holds"]=rows("SELECT h.id,u.name,b.title,h.copy,DATE_FORMAT(h.expires,'%Y-%m-%d %H:%i'),b.id,DATE_FORMAT(h.created_at,'%Y-%m-%d %H:%i'),h.reader FROM holds h JOIN users u ON u.id=h.reader JOIN books b ON b.id=h.book"+filter+" ORDER BY h.id",args);
        out["copies"]=rows("SELECT c.id,c.book,CASE WHEN c.status<>'available' THEN c.status WHEN l.id IS NOT NULL THEN 'borrowed' WHEN h.id IS NOT NULL THEN 'held' ELSE 'available' END,COALESCE(c.barcode,CONCAT('SYSU-',LPAD(c.id,4,'0'))),c.location,c.status FROM copies c LEFT JOIN loans l ON l.active_copy=c.id LEFT JOIN holds h ON h.copy=c.id ORDER BY c.id");
        out["me"]=rows("SELECT u.name,rt.name,rt.max_books,rt.loan_days,rt.renew_count,rt.renew_days,rt.fine_per_day,rt.hold_hours FROM users u JOIN reader_types rt ON rt.id=u.type_id WHERE u.id=?",{user});
        QJsonArray favs;
        for(const auto &fv:rows("SELECT book_id FROM favorites WHERE user_id=? ORDER BY created_at DESC",{user}))
            favs.append(fv.toArray()[0].toInt());
        out["favorites"]=favs;
        Object mediaMap;
        for(const auto &mv:rows("SELECT book_id,COALESCE(intro,''),classic,IF(cover IS NOT NULL AND OCTET_LENGTH(cover)>0,1,0) FROM book_media")) {
            auto m=mv.toArray();
            mediaMap[QString::number(m[0].toInt())]=Object{
                {"intro",m[1].toString()},{"classic",m[2].toInt()!=0},{"hasCover",m[3].toInt()!=0}
            };
        }
        out["media"]=mediaMap;
        if(session.admin) {
            out["users"]=rows("SELECT u.id,u.name,u.role,u.type_id,u.active,(SELECT rt.name FROM reader_types rt WHERE rt.id=u.type_id),(SELECT COUNT(*) FROM loans l WHERE l.reader=u.id AND l.returned IS NULL) FROM users u ORDER BY u.id");
            out["types"]=rows("SELECT id,name,max_books,loan_days,renew_count,renew_days,fine_per_day,hold_hours FROM reader_types ORDER BY id");
            out["stats"]=rows(
                "SELECT t.title,t.isbn,t.loan_cnt,t.fav_cnt,t.search_hits,"
                "(t.loan_cnt*3 + t.fav_cnt*2 + t.search_hits) AS hot_score, t.id "
                "FROM ("
                "  SELECT b.id,b.title,b.isbn,COALESCE(b.search_hits,0) AS search_hits,"
                "  (SELECT COUNT(*) FROM loans l JOIN copies c ON c.id=l.copy WHERE c.book=b.id) AS loan_cnt,"
                "  (SELECT COUNT(*) FROM favorites f WHERE f.book_id=b.id) AS fav_cnt "
                "  FROM books b"
                ") t ORDER BY hot_score DESC, t.loan_cnt DESC, t.id ASC");
            out["audit"]=rows("SELECT DATE_FORMAT(created_at,'%Y-%m-%d %H:%i:%s'),username,op,target,detail FROM audit_log ORDER BY id DESC LIMIT 200");
            addAnalytics(out);
        } else {
            addRecommendations(out);
        }
        return out;
    }
    if(op=="favorite") {
        int bookId=number(p,"id");
        if(!first("SELECT id FROM books WHERE id=?",{bookId}).isValid())
            throw Failure{"未找到对应书目"};
        bool exists=first("SELECT 1 FROM favorites WHERE user_id=? AND book_id=?",{user,bookId}).isValid();
        bool target=p.contains("on")?p["on"].toBool():!exists;
        if(target && !exists) query("INSERT INTO favorites(user_id,book_id) VALUES(?,?)",{user,bookId});
        else if(!target && exists) query("DELETE FROM favorites WHERE user_id=? AND book_id=?",{user,bookId});
        QJsonArray favs;
        for(const auto &fv:rows("SELECT book_id FROM favorites WHERE user_id=? ORDER BY created_at DESC",{user}))
            favs.append(fv.toArray()[0].toInt());
        ++g_dataVersion;
        return {{"ok",true},{"favorite",target},{"favorites",favs},{"version",qint64(g_dataVersion)}};
    }
    if(!session.admin || op=="return" || op=="borrow" || op=="cancel") {
        circulate(p,user,session.admin,r);
        QString detail = session.admin ? "馆员代办" : "读者自助";
        if(session.admin && op=="borrow") {
            auto rname = first("SELECT name FROM users WHERE id=?",{number(p,"readerId")}).toString();
            detail = QString("馆员代借给 %1").arg(rname);
        }
        writeAudit(user,session.name,op,QString("#%1").arg(p.value("id").toVariant().toInt()),detail);
    } else {
        if(op=="exportloans") {
            bool overdueOnly=p.value("overdueOnly").toBool();
            QString where = overdueOnly ? " WHERE l.returned IS NULL AND l.due<NOW()" : "";
            auto allLoans=rows(
                "SELECT l.id,u.name,b.title,c.id,DATE_FORMAT(l.borrowed,'%Y-%m-%d %H:%i'),"
                "DATE_FORMAT(l.due,'%Y-%m-%d %H:%i'),DATE_FORMAT(l.returned,'%Y-%m-%d %H:%i'),l.renewals,"
                "CASE WHEN l.returned IS NOT NULL THEN '已归还' WHEN l.due<NOW() THEN '已逾期' WHEN l.due<=TIMESTAMPADD(DAY,3,NOW()) THEN '即将到期' ELSE '借阅中' END,"
                "IF(l.returned IS NULL, GREATEST(DATEDIFF(NOW(),l.due),0)*rt.fine_per_day, l.fine),"
                "b.id,l.fine_paid,DATE_FORMAT(l.paid_at,'%Y-%m-%d %H:%i') "
                "FROM loans l JOIN copies c ON c.id=l.copy JOIN books b ON b.id=c.book "
                "JOIN users u ON u.id=l.reader JOIN reader_types rt ON rt.id=u.type_id"
                + where + " ORDER BY (l.returned IS NULL) DESC, l.id DESC");
            return {{"ok",true},{"loans",allLoans}};
        } else if(op=="resetuserpwd") {
            int uid=number(p,"id");
            auto newPass=p.value("password").toString();
            if(newPass.isEmpty() || newPass.trimmed()!=newPass || newPass.size()>128)
                throw Failure{"新密码需为 1–128 个字符且首尾无空格"};
            auto uname=first("SELECT name FROM users WHERE id=? AND role='reader'",{uid});
            if(!uname.isValid()) throw Failure{"未找到对应读者账号"};
            auto hash=QString::fromLatin1(digest(newPass,QUuid::createUuid().toRfc4122()));
            query("UPDATE users SET password_hash=? WHERE id=?",{hash,uid});
            writeAudit(user,session.name,"resetuserpwd",uname.toString(),"馆员重置读者密码");
        } else if(op=="setusertype") {
            int uid=number(p,"id");
            int tid=number(p,"type_id");
            if(!first("SELECT id FROM reader_types WHERE id=?",{tid}).isValid())
                throw Failure{"未找到对应读者类别"};
            auto uname=first("SELECT name FROM users WHERE id=? AND role='reader'",{uid});
            if(!uname.isValid()) throw Failure{"未找到对应读者账号"};
            query("UPDATE users SET type_id=? WHERE id=?",{tid,uid});
            auto tname=first("SELECT name FROM reader_types WHERE id=?",{tid}).toString();
            writeAudit(user,session.name,"setusertype",uname.toString(),"变更类别为 "+tname);
        } else if(op=="copyupdate") {
            int cid=number(p,"id");
            auto st=field(p,"status",16);
            if(st!="available" && st!="repair" && st!="lost")
                throw Failure{"复本状态无效（仅支持 available/repair/lost）"};
            auto loc=optional(p,"location",64,"南校总馆");
            if(!first("SELECT id FROM copies WHERE id=?",{cid}).isValid())
                throw Failure{"未找到对应馆藏复本"};
            if(st!="available") {
                if(first("SELECT id FROM loans WHERE active_copy=?",{cid}).isValid())
                    throw Failure{"该馆藏册正在借出中，请先归还后再修改状态"};
                if(first("SELECT id FROM holds WHERE copy=?",{cid}).isValid())
                    throw Failure{"该馆藏册已分配给预约读者，请先处理预约后再修改状态"};
            }
            query("UPDATE copies SET status=?,location=? WHERE id=?",{st,loc,cid});
            writeAudit(user,session.name,"copyupdate",QString("复本 #%1").arg(cid),QString("状态=%1，馆藏地=%2").arg(st,loc));
        } else if(op=="book") {
            auto isbn=field(p,"isbn",32), title=field(p,"title",160), author=field(p,"author",120);
            query("INSERT INTO books(isbn,title,author,category,publisher,pub_year) VALUES(?,?,?,?,?,?) "
                  "ON DUPLICATE KEY UPDATE title=VALUES(title),author=VALUES(author),category=VALUES(category),publisher=VALUES(publisher),pub_year=VALUES(pub_year)",
                  {isbn,title,author,optional(p,"category",32,"未分类"),optional(p,"publisher",80,""),
                   p.value("pub_year").toVariant().toInt()});
            writeAudit(user,session.name,"book",isbn,title);
        } else if(op=="bookimport") {
            auto items=p["rows"].toArray();
            if(items.isEmpty()) throw Failure{"导入数据为空"};
            if(items.size()>500) throw Failure{"单次最多导入 500 条书目"};
            int inserted=0, updated=0, copiesAdded=0;
            for(int idx=0;idx<items.size();++idx) {
                auto obj=items[idx].toObject();
                auto isbn=obj.value("isbn").toString().trimmed();
                auto title=obj.value("title").toString().trimmed();
                auto author=obj.value("author").toString().trimmed();
                auto category=obj.value("category").toString().trimmed();
                if(category.isEmpty()) category="未分类";
                auto publisher=obj.value("publisher").toString().trimmed();
                int year=obj.value("pub_year").toVariant().toInt();
                int addCopies=obj.value("copies").toVariant().toInt();
                auto loc=obj.value("location").toString().trimmed();
                if(loc.isEmpty()) loc="南校总馆";
                if(isbn.isEmpty() || isbn.size()>32) throw Failure{QString("第 %1 行 ISBN 无效").arg(idx+1)};
                if(title.isEmpty() || title.size()>160) throw Failure{QString("第 %1 行书名无效").arg(idx+1)};
                if(author.isEmpty() || author.size()>120) throw Failure{QString("第 %1 行作者无效").arg(idx+1)};
                if(year!=0 && (year<1800 || year>2100)) throw Failure{QString("第 %1 行出版年份无效（%2）").arg(idx+1).arg(year)};
                if(addCopies<0 || addCopies>100) throw Failure{QString("第 %1 行新增册数无效（0–100）").arg(idx+1)};
                bool existed=first("SELECT id FROM books WHERE isbn=?",{isbn}).isValid();
                query("INSERT INTO books(isbn,title,author,category,publisher,pub_year) VALUES(?,?,?,?,?,?) "
                      "ON DUPLICATE KEY UPDATE title=VALUES(title),author=VALUES(author),category=VALUES(category),publisher=VALUES(publisher),pub_year=VALUES(pub_year)",
                      {isbn,title,author,category.left(32),publisher.left(80),year});
                auto bid=first("SELECT id FROM books WHERE isbn=?",{isbn});
                if(existed) ++updated; else ++inserted;
                for(int k=0;k<addCopies;++k) {
                    query("INSERT INTO copies(book,location) VALUES(?,?)",{bid,loc.left(64)});
                    ++copiesAdded;
                }
            }
            assignMissingBarcodes();
            writeAudit(user,session.name,"bookimport",QString("%1 条").arg(items.size()),
                       QString("新增 %1，更新 %2，入藏 %3 册").arg(inserted).arg(updated).arg(copiesAdded));
            allocate();
            ++g_dataVersion;
            return {{"ok",true},{"inserted",inserted},{"updated",updated},{"copiesAdded",copiesAdded},{"version",qint64(g_dataVersion)}};
        } else if(op=="payfine") {
            int loanId=number(p,"id");
            auto q=query("SELECT l.returned,IF(l.returned IS NULL,GREATEST(DATEDIFF(NOW(),l.due),0)*rt.fine_per_day,l.fine),l.fine_paid "
                         "FROM loans l JOIN users u ON u.id=l.reader JOIN reader_types rt ON rt.id=u.type_id WHERE l.id=?",{loanId});
            if(!q.next()) throw Failure{"未找到对应借阅记录"};
            double fineAmt=q.value(1).toDouble();
            if(fineAmt<=0.001) throw Failure{"该记录暂无待缴滞纳金"};
            if(q.value(2).toInt()!=0) throw Failure{"该笔滞纳金已结清"};
            query("UPDATE loans SET fine=?,fine_paid=1,paid_at=NOW() WHERE id=?",{fineAmt,loanId});
            writeAudit(user,session.name,"payfine",QString("借阅 #%1").arg(loanId),QString("结清滞纳金 ¥%1").arg(fineAmt,0,'f',2));
        } else if(op=="media") {
            int bookId=number(p,"id");
            if(!first("SELECT id FROM books WHERE id=?",{bookId}).isValid()) throw Failure{"书目不存在"};
            QString intro=p.value("intro").toString().left(2000);
            int classic=p.value("classic").toBool()?1:0;
            QByteArray img=QByteArray::fromBase64(p.value("image").toString().toLatin1());
            if(img.isEmpty()) {
                query("INSERT INTO book_media(book_id,intro,classic) VALUES(?,?,?) "
                      "ON DUPLICATE KEY UPDATE intro=VALUES(intro),classic=VALUES(classic)",
                      {bookId,intro,classic});
            } else {
                query("INSERT INTO book_media(book_id,intro,classic,cover) VALUES(?,?,?,?) "
                      "ON DUPLICATE KEY UPDATE intro=VALUES(intro),classic=VALUES(classic),cover=VALUES(cover)",
                      {bookId,intro,classic,img});
            }
            writeAudit(user,session.name,"media",QString("书目 #%1").arg(bookId),classic?"设为经典选读":"更新封面与简介");
        } else if(op=="bookoff" || op=="bookon") {
            int book=number(p,"id");
            if(op=="bookoff" && first("SELECT id FROM holds WHERE book=? LIMIT 1",{book}).isValid())
                throw Failure{"仍有预约记录，请先处理预约"};
            if(op=="bookoff" && first("SELECT COUNT(*) FROM loans l JOIN copies c ON c.id=l.copy WHERE c.book=? AND l.returned IS NULL",{book}).toInt()>0)
                throw Failure{"该书还有未归还的借阅，不能注销"};
            query("UPDATE books SET active=? WHERE id=?",{op=="bookon"?1:0,book});
            writeAudit(user,session.name,op,QString("书目 #%1").arg(book),op=="bookon"?"恢复书目":"注销书目");
        } else if(op=="useroff" || op=="useron") {
            int uid=number(p,"id");
            if(op=="useroff" && first("SELECT id FROM holds WHERE reader=? LIMIT 1",{uid}).isValid())
                throw Failure{"仍有预约记录，请先处理预约"};
            if(op=="useroff" && first("SELECT COUNT(*) FROM loans WHERE reader=? AND returned IS NULL",{uid}).toInt()>0)
                throw Failure{"该读者还有未归还的图书，不能注销"};
            query("UPDATE users SET active=? WHERE id=? AND role='reader'",{op=="useron"?1:0,uid});
            writeAudit(user,session.name,op,QString("读者 #%1").arg(uid),op=="useron"?"恢复读者":"注销读者");
        } else if(op=="types") {
            int tid=number(p,"id");
            int holdH=p.contains("hold_hours")?number(p,"hold_hours",720,1):48;
            QVariant fineArg;
            if(p.contains("fine_per_day")) {
                auto fs=p.value("fine_per_day").toVariant().toString().trimmed();
                if(!fs.isEmpty()) {
                    bool ok=false;
                    double fv=fs.toDouble(&ok);
                    if(!ok || fv<0.0 || fv>100.0) throw Failure{"滞纳金单价需在 0–100 元/天之间"};
                    fineArg=fv;
                }
            }
            query("UPDATE reader_types SET max_books=?,loan_days=?,renew_count=?,renew_days=?,fine_per_day=COALESCE(?,fine_per_day),hold_hours=? WHERE id=?",
                  {number(p,"max_books",3650),number(p,"loan_days",3650),number(p,"renew_count",3650,0),
                   number(p,"renew_days",3650),fineArg,holdH,tid});
            writeAudit(user,session.name,"types",QString("类别 #%1").arg(tid),QString("保留时长 %1h").arg(holdH));
        } else if(op=="copies") {
            int count=number(p,"count",100),book=number(p,"id");
            QString loc=optional(p,"location",64,"南校总馆");
            for(int i=0;i<count;++i) query("INSERT INTO copies(book,location) VALUES(?,?)",{book,loc});
            assignMissingBarcodes();
            writeAudit(user,session.name,"copies",QString("书目 #%1").arg(book),QString("新增 %1 册（%2）").arg(count).arg(loc));
        } else if(op=="user") {
            int typeId=p.value("type_id").toVariant().toInt();
            auto uname=field(p,"name",64);
            createUser(uname,field(p,"password",128),"reader",typeId>0?typeId:1);
            writeAudit(user,session.name,"user",uname,QString("类别 #%1").arg(typeId>0?typeId:1));
        }
        else if(op=="rules") {
            query("UPDATE rules SET max_books=?,days=?,renew_count=?,renew_days=?,hold_hours=? WHERE id=1",{number(p,"max_books",3650),number(p,"days",3650),number(p,"renew_count",3650,0),number(p,"renew_days",3650),number(p,"hold_hours",3650)});
            writeAudit(user,session.name,"rules","全局规则","更新全局借阅规则");
        }
        else throw Failure{"管理员操作无效"};
    }
    allocate();
    ++g_dataVersion;
    Object res{{"ok",true},{"version",qint64(g_dataVersion)}};
    if(op=="return") {
        auto f=first("SELECT fine FROM loans WHERE id=?",{number(p,"id")});
        if(f.isValid()) res["fine"]=f.toDouble();
    } else if(op=="borrow") {
        int readerUid = session.admin ? number(p,"readerId") : user;
        auto dueStr=first("SELECT DATE_FORMAT(l.due,'%Y-%m-%d %H:%i') FROM loans l JOIN copies c ON c.id=l.copy "
                          "WHERE l.reader=? AND c.book=? AND l.returned IS NULL ORDER BY l.id DESC LIMIT 1",
                          {readerUid, number(p,"id")});
        if(dueStr.isValid()) res["due"]=dueStr.toString();
    } else if(op=="renew") {
        auto dueStr=first("SELECT DATE_FORMAT(due,'%Y-%m-%d %H:%i') FROM loans WHERE id=?",{number(p,"id")});
        if(dueStr.isValid()) res["due"]=dueStr.toString();
    }
    return res;
}

bool columnExists(const QString &table, const QString &column) {
    return first("SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME=? AND COLUMN_NAME=?",
                 {table, column}).toInt() > 0;
}

/* 让旧库自动长出新表与新列，升级时不必手工执行 SQL */
void ensureSchema() {
    query("CREATE TABLE IF NOT EXISTS reader_types ("
          "id INT AUTO_INCREMENT PRIMARY KEY,"
          "name VARCHAR(32) NOT NULL UNIQUE,"
          "max_books INT NOT NULL,"
          "loan_days INT NOT NULL,"
          "renew_count INT NOT NULL,"
          "renew_days INT NOT NULL,"
          "fine_per_day DECIMAL(6,2) NOT NULL DEFAULT 0.20"
          ") ENGINE=InnoDB");
    query("INSERT IGNORE INTO reader_types(id,name,max_books,loan_days,renew_count,renew_days,fine_per_day) VALUES"
          "(1,'本科生',5,30,1,15,0.20),(2,'研究生',10,60,2,30,0.10),(3,'教职工',20,90,3,30,0.05)");
    if (!columnExists("users", "type_id"))    query("ALTER TABLE users ADD COLUMN type_id INT NOT NULL DEFAULT 1");
    if (!columnExists("users", "active"))     query("ALTER TABLE users ADD COLUMN active TINYINT NOT NULL DEFAULT 1");
    if (!columnExists("books", "category"))   query("ALTER TABLE books ADD COLUMN category VARCHAR(32) NOT NULL DEFAULT '未分类'");
    if (!columnExists("books", "publisher"))  query("ALTER TABLE books ADD COLUMN publisher VARCHAR(80) NOT NULL DEFAULT ''");
    if (!columnExists("books", "pub_year"))   query("ALTER TABLE books ADD COLUMN pub_year INT NOT NULL DEFAULT 0");
    if (!columnExists("books", "active"))     query("ALTER TABLE books ADD COLUMN active TINYINT NOT NULL DEFAULT 1");
    if (!columnExists("books", "search_hits")) query("ALTER TABLE books ADD COLUMN search_hits INT NOT NULL DEFAULT 0");
    if (!columnExists("loans", "fine"))       query("ALTER TABLE loans ADD COLUMN fine DECIMAL(6,2) NOT NULL DEFAULT 0");
    if (!columnExists("loans", "fine_paid"))  query("ALTER TABLE loans ADD COLUMN fine_paid TINYINT NOT NULL DEFAULT 0");
    if (!columnExists("loans", "paid_at"))    query("ALTER TABLE loans ADD COLUMN paid_at DATETIME NULL");
    if (!columnExists("reader_types", "hold_hours")) query("ALTER TABLE reader_types ADD COLUMN hold_hours INT NOT NULL DEFAULT 48");
    if (!columnExists("copies", "barcode"))   query("ALTER TABLE copies ADD COLUMN barcode VARCHAR(32) NULL");
    if (!columnExists("copies", "location"))  query("ALTER TABLE copies ADD COLUMN location VARCHAR(64) NOT NULL DEFAULT '南校总馆'");
    if (!columnExists("copies", "status"))    query("ALTER TABLE copies ADD COLUMN status ENUM('available','repair','lost') NOT NULL DEFAULT 'available'");
    if (!columnExists("holds", "created_at")) query("ALTER TABLE holds ADD COLUMN created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP");
    assignMissingBarcodes();
    if (!first("SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='copies' AND COLUMN_NAME='barcode' AND NON_UNIQUE=0").toInt())
        query("ALTER TABLE copies ADD UNIQUE INDEX idx_copies_barcode (barcode)");
    query("CREATE TABLE IF NOT EXISTS favorites ("
          "user_id INT NOT NULL,"
          "book_id INT NOT NULL,"
          "created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
          "PRIMARY KEY(user_id, book_id),"
          "FOREIGN KEY(user_id) REFERENCES users(id) ON DELETE CASCADE,"
          "FOREIGN KEY(book_id) REFERENCES books(id) ON DELETE CASCADE"
          ") ENGINE=InnoDB");
    query("CREATE TABLE IF NOT EXISTS book_media ("
          "book_id INT PRIMARY KEY,"
          "intro TEXT,"
          "classic TINYINT NOT NULL DEFAULT 0,"
          "cover MEDIUMBLOB,"
          "updated_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,"
          "FOREIGN KEY(book_id) REFERENCES books(id) ON DELETE CASCADE"
          ") ENGINE=InnoDB");
    query("CREATE TABLE IF NOT EXISTS audit_log ("
          "id INT AUTO_INCREMENT PRIMARY KEY,"
          "user_id INT,"
          "username VARCHAR(64) NOT NULL DEFAULT '',"
          "op VARCHAR(32) NOT NULL,"
          "target VARCHAR(128) NOT NULL DEFAULT '',"
          "detail VARCHAR(255) NOT NULL DEFAULT '',"
          "created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP"
          ") ENGINE=InnoDB");
    query("CREATE TABLE IF NOT EXISTS search_logs ("
          "id INT AUTO_INCREMENT PRIMARY KEY,"
          "user_id INT,"
          "keyword VARCHAR(120) NOT NULL,"
          "result_count INT NOT NULL DEFAULT 0,"
          "created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP"
          ") ENGINE=InnoDB");

    // Seed 2,000 realistic historical borrowing records across past 6 months for vivid heatmap & analytics
    const int currentLoans = first("SELECT COUNT(*) FROM loans").toInt();
    if (currentLoans < 500) {
        auto readerRows = rows("SELECT id FROM users WHERE role='reader' AND active=1 ORDER BY id");
        auto copyRows = rows("SELECT c.id FROM copies c JOIN books b ON b.id=c.book WHERE b.active=1 AND c.status='available' ORDER BY c.id LIMIT 120");
        if (!readerRows.isEmpty() && copyRows.size() >= 6) {
            const int toAdd = 2000 - currentLoans;
            const int activePool = qMax(4, int(copyRows.size() * 0.72)); // leave ~28% books idle for circulation rate
            // Realistic campus weights:
            // Weekday weights (Mon..Sun): Tue/Wed/Thu busiest, Sat moderate, Sun quieter
            static const int wdWeights[7] = {15, 20, 24, 21, 14, 10, 8}; // sum = 112
            // Time slot weights (08-10, 10-12, 12-14, 14-16, 16-18, 18-22)
            static const int slotStart[6] = {8, 10, 12, 14, 16, 18};
            static const int slotSpan[6]  = {2, 2, 2, 2, 2, 4};
            static const int slotBase[7][6] = {
                { 8, 16,  7, 22, 15, 20}, // Mon
                {10, 19,  8, 28, 18, 25}, // Tue
                {11, 21,  9, 34, 22, 28}, // Wed (peak afternoon + evening)
                {10, 20,  8, 30, 19, 24}, // Thu
                { 9, 17,  7, 20, 13, 14}, // Fri
                { 5, 14,  8, 18, 15, 12}, // Sat
                { 3,  9,  6, 13, 12, 18}  // Sun (quiet morning, busy evening study)
            };

            auto pickWeighted = [](quint32 &rng, const int *w, int count) -> int {
                int sum = 0;
                for (int i = 0; i < count; ++i) sum += w[i];
                rng = rng * 1664525u + 1013904223u;
                int target = int((rng >> 8) % quint32(sum));
                for (int i = 0; i < count; ++i) {
                    if (target < w[i]) return i;
                    target -= w[i];
                }
                return count - 1;
            };

            quint32 rng = 20261222u;
            QDate todayDate = QDate::currentDate();
            QStringList batchValues;
            batchValues.reserve(200);
            auto flushBatch = [&]() {
                if (batchValues.isEmpty()) return;
                query("INSERT INTO loans(reader,copy,borrowed,due,returned,renewals,fine) VALUES " + batchValues.join(','));
                batchValues.clear();
            };

            for (int i = 0; i < toAdd; ++i) {
                int rid = readerRows[i % readerRows.size()].toArray()[0].toInt();
                // Power-law popularity: squared random skews toward top titles
                rng = rng * 1664525u + 1013904223u;
                double u = double(rng & 0xFFFFu) / 65536.0;
                int copyIdx = qMin(activePool - 1, int(u * u * activePool));
                int cid = copyRows[copyIdx].toArray()[0].toInt();

                int targetWd = pickWeighted(rng, wdWeights, 7); // 0=Mon..6=Sun
                int slot = pickWeighted(rng, slotBase[targetWd], 6);

                // Pick week offset across past 25 weeks (~6 months) with gentle recent growth
                rng = rng * 1664525u + 1013904223u;
                int weeksAgo = int((rng >> 10) % 25u) + 1;
                QDate d = todayDate.addDays(-weeksAgo * 7);
                int curWd = d.dayOfWeek() - 1; // 0=Mon..6=Sun
                d = d.addDays(targetWd - curWd);
                if (d >= todayDate.addDays(-2)) d = d.addDays(-7);

                rng = rng * 1664525u + 1013904223u;
                int hr = slotStart[slot] + int((rng >> 12) % quint32(slotSpan[slot]));
                int mn = int((rng >> 4) % 60u);
                int dur = 5 + int((rng >> 16) % 20u);

                QDateTime bTime(d, QTime(hr, mn, 0));
                QDateTime dTime = bTime.addDays(30);
                QDateTime rTime = bTime.addDays(dur);
                if (rTime >= QDateTime::currentDateTime()) rTime = QDateTime::currentDateTime().addSecs(-3600);
                int renews = (rng % 7 == 0) ? 1 : 0;

                batchValues.append(QString("(%1,%2,'%3','%4','%5',%6,0)")
                    .arg(rid).arg(cid)
                    .arg(bTime.toString("yyyy-MM-dd HH:mm:ss"))
                    .arg(dTime.toString("yyyy-MM-dd HH:mm:ss"))
                    .arg(rTime.toString("yyyy-MM-dd HH:mm:ss"))
                    .arg(renews));
                if (batchValues.size() >= 200) flushBatch();
            }
            flushBatch();

            // Add 1 realistic active overdue demo loan if reader1 has < 3 active loans and copy is free
            int r0 = readerRows[0].toArray()[0].toInt();
            if (first("SELECT COUNT(*) FROM loans WHERE reader=? AND returned IS NULL", {r0}).toInt() < 3) {
                auto freeCopy = first("SELECT id FROM copies WHERE status='available' AND id NOT IN (SELECT active_copy FROM loans WHERE active_copy IS NOT NULL) ORDER BY id DESC LIMIT 1");
                if (freeCopy.isValid()) {
                    QDateTime bOver = QDateTime::currentDateTime().addDays(-35);
                    bOver.setTime(QTime(15, 20, 0));
                    QDateTime dOver = bOver.addDays(30);
                    query("INSERT INTO loans(reader,copy,borrowed,due,returned,renewals,fine) VALUES(?,?,?,?,NULL,0,0)",
                          {r0, freeCopy, bOver.toString("yyyy-MM-dd HH:mm:ss"), dOver.toString("yyyy-MM-dd HH:mm:ss")});
                }
            }
            writeAudit(0, "system", "seed_loans", "演示借阅数据", QString("批量补齐 %1 条历史借阅用于热力图与趋势分析").arg(toAdd));
        }
    }
}

void seedDemo(bool reset) {
    struct Row { const char *isbn; const char *title; const char *author; const char *category; const char *publisher; int year; int copies; };
    static const Row demo[] = {
        {"978-7-04-059125-5","数据库系统概论","王珊, 萨师煊","计算机","高等教育出版社",2023,4},
        {"978-7-115-54792-1","C++ Primer 中文版","Stanley B. Lippman 等","计算机","人民邮电出版社",2022,3},
        {"978-7-111-63237-6","深入理解计算机系统","Randal E. Bryant","计算机","机械工业出版社",2022,2},
        {"978-7-111-54678-3","算法导论","Thomas H. Cormen 等","计算机","机械工业出版社",2020,3},
        {"978-7-121-37456-7","计算机网络","谢希仁","计算机","电子工业出版社",2021,3},
        {"978-7-111-52369-6","操作系统概念","Abraham Silberschatz","计算机","机械工业出版社",2019,2},
        {"978-7-5442-9756-1","百年孤独","加西亚·马尔克斯","文学","南海出版公司",2019,3},
        {"978-7-5063-9534-6","活着","余华","文学","作家出版社",2020,4},
        {"978-7-02-000220-7","围城","钱钟书","文学","人民文学出版社",2018,2},
        {"978-7-5302-1668-0","平凡的世界","路遥","文学","北京十月文艺出版社",2021,3},
        {"978-7-229-03098-2","三体","刘慈欣","文学","重庆出版社",2020,4},
        {"978-7-5086-7688-2","人类简史：从动物到上帝","尤瓦尔·赫拉利","历史","中信出版社",2020,3},
        {"978-7-101-05203-9","万历十五年","黄仁宇","历史","中华书局",2019,2},
        {"978-7-108-06375-7","中国历代政治得失","钱穆","历史","生活·读书·新知三联书店",2018,2},
        {"978-7-208-16501-5","乡土中国","费孝通","社科","上海人民出版社",2020,2},
        {"978-7-300-26555-9","社会学概论新修","郑杭生","社科","中国人民大学出版社",2019,2},
        {"978-7-208-17133-6","置身事内：中国政府与经济发展","兰小欢","社科","上海人民出版社",2021,3},
        {"978-7-301-25691-2","经济学原理","N. 格里高利·曼昆","经济","北京大学出版社",2020,3},
        {"978-7-100-00646-0","国富论","亚当·斯密","经济","商务印书馆",2019,2},
        {"978-7-5494-1873-1","艺术的故事","E. H. 贡布里希","艺术","广西美术出版社",2019,2}
    };
    if(reset) {
        query("DELETE FROM favorites");
        query("DELETE FROM holds");
        query("DELETE FROM loans");
        query("DELETE FROM copies");
        query("DELETE FROM books");
        qInfo()<<"existing catalogue cleared";
    }
    for (const auto &row : demo) {
        query("INSERT INTO books(isbn,title,author,category,publisher,pub_year) VALUES(?,?,?,?,?,?) "
              "ON DUPLICATE KEY UPDATE title=VALUES(title),author=VALUES(author),category=VALUES(category),publisher=VALUES(publisher),pub_year=VALUES(pub_year)",
              {row.isbn,row.title,row.author,row.category,row.publisher,row.year});
        auto id=first("SELECT id FROM books WHERE isbn=?",{row.isbn});
        int have=first("SELECT COUNT(*) FROM copies WHERE book=?",{id}).toInt();
        for(int i=have;i<row.copies;++i) query("INSERT INTO copies(book) VALUES(?)",{id});
    }
    qInfo()<<"seed done: %d books"<<int(sizeof(demo)/sizeof(demo[0]));
}

void httpRespond(QTcpSocket *socket, int code, const QByteArray &payload) {
    const char *reason = code==200?"OK":code==204?"No Content":code==404?"Not Found":"Bad Request";
    QByteArray head;
    head += "HTTP/1.1 " + QByteArray::number(code) + " " + reason + "\r\n";
    head += "Content-Type: application/json; charset=utf-8\r\n";
    head += "Content-Length: " + QByteArray::number(payload.size()) + "\r\n";
    head += "Access-Control-Allow-Origin: *\r\n";
    head += "Access-Control-Allow-Methods: POST, GET, OPTIONS\r\n";
    head += "Access-Control-Allow-Headers: Content-Type\r\n";
    head += "Cache-Control: no-store\r\n";
    head += "Connection: close\r\n\r\n";
    socket->write(head);
    if(code!=204) socket->write(payload);
    socket->disconnectFromHost();
}

bool httpSendResource(QTcpSocket *socket, const QString &resPath, const QByteArray &mime, bool cacheable) {
    QFile f(resPath);
    if(!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray body = f.readAll();
    QByteArray head;
    head += "HTTP/1.1 200 OK\r\n";
    head += "Content-Type: " + mime + "\r\n";
    head += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    head += "Access-Control-Allow-Origin: *\r\n";
    head += cacheable ? "Cache-Control: public, max-age=86400\r\n" : "Cache-Control: no-store\r\n";
    head += "Connection: close\r\n\r\n";
    socket->write(head);
    socket->write(body);
    socket->disconnectFromHost();
    return true;
}

static bool isSafeAssetName(const QString &name) {
    if(name.isEmpty() || name.size()>128 || name.contains("..")) return false;
    for(const QChar &ch : name) {
        if(!ch.isLetterOrNumber() && ch!='_' && ch!='-' && ch!='.') return false;
    }
    return true;
}

static QStringList localLanIps() {
    QStringList ips;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        const auto f = iface.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack))
            continue;
        for (const auto &entry : iface.addressEntries()) {
            const auto ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol) continue;
            const auto s = ip.toString();
            if (!s.startsWith("127.") && !s.startsWith("169.254.")) ips << s;
        }
    }
    ips.removeDuplicates();
    return ips;
}

static void printLanHint(quint16 tcpPort, quint16 httpPort, bool lan) {
    if (!lan) return;
    const auto ips = localLanIps();
    if (ips.isEmpty()) return;
    QStringList qtAddrs, webAddrs;
    for (const auto &ip : ips) {
        qtAddrs << QString("%1:%2").arg(ip).arg(tcpPort);
        webAddrs << QString("http://%1:%2").arg(ip).arg(httpPort);
    }
    qInfo().noquote() << "LAN Qt Server:" << qtAddrs.join("  |  ");
    qInfo().noquote() << "LAN Mobile & API:" << webAddrs.join("  |  ");
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    // The Qt MySQL driver is built against the MariaDB client shipped with
    // MSYS2/ucrt64.  Qt Creator does not inherit that directory in PATH, so
    // the plugin can be discovered but its dependent DLL cannot be loaded.
    // Add the application directory and the local toolchain directory before
    // creating the database connection.
#ifdef Q_OS_WIN
    const auto appDir = QCoreApplication::applicationDirPath();
    const auto dllDir = qEnvironmentVariable("LIB_DLL_DIR").trimmed();
    QString newPath = appDir + QDir::listSeparator() + qEnvironmentVariable("PATH");
    if (!dllDir.isEmpty() && QDir(dllDir).exists()) {
        newPath = appDir + QDir::listSeparator() + dllDir + QDir::listSeparator() + qEnvironmentVariable("PATH");
        SetDllDirectoryW(reinterpret_cast<LPCWSTR>(dllDir.utf16()));
    }
    qputenv("PATH", newPath.toLocal8Bit());
#endif
    // Qt Creator stops the previous managed run when another target is run.
    // In the server run configuration we therefore launch an independent
    // child and let this short-lived launcher report readiness back to Qt
    // Creator.  The child keeps serving while LibraryClient is started.
  const bool setupOnly = app.arguments().contains("--init")
                      || app.arguments().contains("--seed")
                      || app.arguments().contains("--reseed")
                      || app.arguments().contains("--reset-password");
  const bool qtcDetach = qEnvironmentVariableIsSet("DB_PASSWORD")
                         && !setupOnly
                         && !app.arguments().contains("--qtc-detached");
    if (qtcDetach) {
        QStringList childArgs = app.arguments().mid(1);
        childArgs << "--qtc-detached";
        // `start` creates a new Windows process outside Qt Creator's job
        // object, so launching the child this way survives starting another
        // run configuration in the same Qt Creator instance.
        QStringList startArgs{QStringLiteral("/c"), QStringLiteral("start"), QString(),
                              QStringLiteral("LibraryServer.exe")};
        startArgs += childArgs;
        if (!QProcess::startDetached(QStringLiteral("C:/Windows/System32/cmd.exe"),
                                     startArgs,
                                     QCoreApplication::applicationDirPath())) {
            qCritical() << "Unable to detach LibraryServer";
            return 1;
        }
        QElapsedTimer timer;
        timer.start();
        bool tcpReady = false;
        bool httpReady = false;
        while (timer.elapsed() < 8000 && (!tcpReady || !httpReady)) {
            QTcpSocket tcp;
            tcp.connectToHost(QHostAddress::LocalHost, 8765);
            tcpReady = tcp.waitForConnected(150);
            if (tcpReady) tcp.disconnectFromHost();
            QTcpSocket http;
            http.connectToHost(QHostAddress::LocalHost, 8766);
            httpReady = http.waitForConnected(150);
            if (httpReady) http.disconnectFromHost();
            if (!tcpReady || !httpReady) QThread::msleep(100);
        }
        if (!tcpReady || !httpReady) {
            qCritical() << "Detached LibraryServer did not open ports 8765/8766";
            return 1;
        }
        bool lan = qEnvironmentVariable("LIB_BIND", "any").trimmed().toLower() != "local";
        qInfo().noquote() << QString("LibraryServer ready, TCP 8765 HTTP 8766 (bind: %1)").arg(lan ? "LAN/0.0.0.0" : "127.0.0.1");
        printLanHint(8765, 8766, lan);
        return 0;
    }
    bool init=app.arguments().contains("--init");
    bool seed=app.arguments().contains("--seed");
    bool reseed=app.arguments().contains("--reseed");
    bool resetPassword=app.arguments().contains("--reset-password");
    // Use the official Qt ODBC plugin by default.  The Qt online installer
    // does not ship a QMYSQL plugin, while this machine already has the
    // 64-bit MySQL ODBC 8.0 driver installed.
    auto driver=qEnvironmentVariable("LIB_DB_DRIVER","QODBC");
    auto db=QSqlDatabase::addDatabase(driver);
    db.setHostName(qEnvironmentVariable("DB_HOST","127.0.0.1"));
    db.setPort(qEnvironmentVariableIntValue("DB_PORT")?qEnvironmentVariableIntValue("DB_PORT"):3306);
    db.setUserName(qEnvironmentVariable("DB_USER","root"));
    db.setPassword(qEnvironmentVariable("DB_PASSWORD"));
    if(driver=="QODBC") {
        auto dsn=qEnvironmentVariable("LIB_ODBC_DSN");
        if(dsn.isEmpty()) {
            dsn=QStringLiteral("DRIVER={MySQL ODBC 8.0 Unicode Driver};SERVER=%1;PORT=%2;DATABASE=campus_library;UID=%3;PWD=%4;")
                .arg(db.hostName()).arg(db.port()).arg(db.userName()).arg(db.password());
        }
        db.setDatabaseName(dsn);
    }
    else if(!init) db.setDatabaseName("campus_library");
    auto ensureDb=[&]() -> bool {
        if(db.isOpen()) {
            QSqlQuery ping(db);
            if(ping.exec("SELECT 1")) return true;
            db.close();
        }
        if(!db.open()) return false;
        if(!init) {
            QSqlQuery useDb(db);
            if(!useDb.exec("USE campus_library")) return false;
        }
        return true;
    };
    try {
        if(!db.open()) {
            if(init || seed || reseed || resetPassword)
                throw Failure{db.lastError().text()+" | Qt drivers: "+QSqlDatabase::drivers().join(", ")};
            qWarning().noquote()<<"MySQL 暂不可用，服务端将以降级模式监听并自动重试："<<db.lastError().text();
        } else {
            if(init) {initialize();return 0;}
            QSqlQuery selectDatabase(db);
            if(!selectDatabase.exec("USE campus_library")) throw Failure{selectDatabase.lastError().text()};
            ensureSchema();
            if(resetPassword) { resetUserPassword(); return 0; }
            if(reseed) { seedDemo(true); return 0; }
            if(seed) { seedDemo(false); return 0; }
        }
    } catch(const Failure &e) {qCritical().noquote()<<e.message;return 1;}
    QLockFile lock(portFile()+".lock");
    if(!lock.tryLock()) { qCritical()<<"LibraryServer already running"; return 1; }
    QTcpServer server;
    QObject::connect(&server,&QTcpServer::newConnection,&app,[&]{
        while(server.hasPendingConnections()) {
            auto s=server.nextPendingConnection();
            s->setReadBufferSize(2*1024*1024);
            QTimer::singleShot(15000,s,[s]{s->disconnectFromHost();});
            QObject::connect(s,&QTcpSocket::disconnected,s,&QObject::deleteLater);
            QObject::connect(s,&QTcpSocket::readyRead,s,[s,&db,&ensureDb]{
                if(s->bytesAvailable()>2*1024*1024){s->abort();return;}
                if(!s->canReadLine()) return;
                Object response;
                try {
                    if(!ensureDb()) throw Failure{"数据库连接失败，请检查 MySQL 服务是否启动"};
                    if(!db.transaction()) throw Failure{db.lastError().text()};
                    response=execute(QJsonDocument::fromJson(s->readLine()).object());
                    if(!db.commit()) throw Failure{db.lastError().text()};
                } catch(const Failure &e){if(db.isOpen()) db.rollback();response={{"error",e.message}};}
                s->write(QJsonDocument(response).toJson(QJsonDocument::Compact)+"\n");
                s->disconnectFromHost();
            });
        }
    });
    bool lan=qEnvironmentVariable("LIB_BIND","any").trimmed().toLower()!="local";
    const QHostAddress host(lan?QHostAddress::AnyIPv4:QHostAddress::LocalHost);
    if(!server.listen(host,8765) && !server.listen(host,18765)){qCritical()<<server.errorString();return 1;}

    QTcpServer http;
    QObject::connect(&http,&QTcpServer::newConnection,&app,[&]{
        while(http.hasPendingConnections()) {
            auto s=http.nextPendingConnection();
            s->setReadBufferSize(2*1024*1024);
            QTimer::singleShot(15000,s,[s]{s->disconnectFromHost();});
            QObject::connect(s,&QTcpSocket::disconnected,s,&QObject::deleteLater);
            auto buffer=QSharedPointer<QByteArray>::create();
            QObject::connect(s,&QTcpSocket::readyRead,s,[s,buffer,&db,&ensureDb]{
                buffer->append(s->readAll());
                if(buffer->size()>2*1024*1024){s->abort();return;}
                int headEnd=buffer->indexOf("\r\n\r\n");
                if(headEnd<0) return;
                auto lines=buffer->left(headEnd).split('\n');
                auto requestLine=lines.value(0).trimmed().split(' ');
                QString method=QString::fromLatin1(requestLine.value(0)).toUpper();
                QString path=QString::fromLatin1(requestLine.value(1));
                int length=0;
                for(int i=1;i<lines.size();++i) {
                    auto line=lines[i].trimmed();
                    if(line.toLower().startsWith("content-length:"))
                        length=line.mid(15).trimmed().toInt();
                }
                if(buffer->size()<headEnd+4+length) return;
                QByteArray body=buffer->mid(headEnd+4,length);
                buffer->clear();

                if(method=="OPTIONS"){httpRespond(s,204,{});return;}
                const QString cleanPath = path.section('?',0,0);
                if(method=="GET") {
                    if(cleanPath=="/" || cleanPath=="/index.html") {
                        if(httpSendResource(s,":/mobile/index.html","text/html; charset=utf-8",false)) return;
                    } else if(cleanPath=="/app.js") {
                        if(httpSendResource(s,":/mobile/app.js","text/javascript; charset=utf-8",false)) return;
                    } else if(cleanPath=="/style.css") {
                        if(httpSendResource(s,":/mobile/style.css","text/css; charset=utf-8",false)) return;
                    } else if(cleanPath.startsWith("/campus/")) {
                        const QString name = cleanPath.mid(8);
                        if(isSafeAssetName(name)) {
                            const QByteArray mime = name.endsWith(".png",Qt::CaseInsensitive) ? "image/png" : "image/jpeg";
                            if(httpSendResource(s,":/campus/"+name,mime,true)) return;
                        }
                        httpRespond(s,404,R"({"error":"asset not found"})");
                        return;
                    } else if(cleanPath.startsWith("/jackets/")) {
                        const QString name = QUrl::fromPercentEncoding(cleanPath.mid(9).toUtf8());
                        if(isSafeAssetName(name) && httpSendResource(s,":/jackets/"+name,"image/jpeg",true)) return;
                        httpRespond(s,404,R"({"error":"cover not found"})");
                        return;
                    }
                }
                if(method=="GET" && cleanPath=="/api/health"){
                    bool dbOk=ensureDb();
                    httpRespond(s,200,dbOk?QByteArrayLiteral(R"({"ok":true,"db":true})"):QByteArrayLiteral(R"({"ok":false,"db":false})"));
                    return;
                }
                if(method=="GET" && path.startsWith("/api/cover/")){
                    int bid=path.mid(11).section('?',0,0).toInt();
                    if(bid>0 && ensureDb()) {
                        auto cov=first("SELECT cover FROM book_media WHERE book_id=?",{bid}).toByteArray();
                        if(!cov.isEmpty()) {
                            QByteArray head="HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\nContent-Length: "
                                +QByteArray::number(cov.size())
                                +"\r\nAccess-Control-Allow-Origin: *\r\nCache-Control: private, max-age=3600\r\nConnection: close\r\n\r\n";
                            s->write(head); s->write(cov); s->disconnectFromHost();
                            return;
                        }
                    }
                    httpRespond(s,404,R"({"error":"cover not found"})");
                    return;
                }
                if(method!="POST" || path!="/api"){httpRespond(s,404,R"({"error":"not found"})");return;}

                Object response;
                try {
                    if(!ensureDb()) throw Failure{"数据库连接失败，请检查 MySQL 服务是否启动"};
                    if(!db.transaction()) throw Failure{db.lastError().text()};
                    response=execute(QJsonDocument::fromJson(body).object());
                    if(!db.commit()) throw Failure{db.lastError().text()};
                } catch(const Failure &e) {
                    if(db.isOpen()) db.rollback();
                    response={{"error",e.message}};
                } catch(...) {
                    if(db.isOpen()) db.rollback();
                    response={{"error","请求处理失败"}};
                }
                httpRespond(s,200,QJsonDocument(response).toJson(QJsonDocument::Compact));
            });
        }
    });
    if(!http.listen(host,8766) && !http.listen(host,18766)){qCritical()<<"HTTP:"<<http.errorString();return 1;}

    QSaveFile ports(portFile());
    const auto config=QJsonDocument(Object{{"tcp",server.serverPort()},{"http",http.serverPort()}}).toJson();
    if(!ports.open(QIODevice::WriteOnly) || ports.write(config)!=config.size() || !ports.commit()) {
        qCritical()<<"Cannot write port configuration:"<<ports.errorString();
        return 1;
    }
    qInfo().noquote()<<QString("LibraryServer ready, TCP %1 HTTP %2 (bind: %3)")
                          .arg(server.serverPort()).arg(http.serverPort()).arg(lan?"LAN/0.0.0.0":"127.0.0.1");
    printLanHint(server.serverPort(), http.serverPort(), lan);
    return app.exec();
}

