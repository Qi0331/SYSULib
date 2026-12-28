#include "circulation.h"

void allocate() {
    query("DELETE FROM holds WHERE expires<=NOW()");
    auto queue=rows("SELECT h.id,h.book,COALESCE(rt.hold_hours,(SELECT hold_hours FROM rules WHERE id=1)) "
                    "FROM holds h JOIN users u ON u.id=h.reader LEFT JOIN reader_types rt ON rt.id=u.type_id "
                    "WHERE h.copy IS NULL ORDER BY h.id");
    for(const auto &v:queue) {
        auto h=v.toArray();
        auto copy=first("SELECT id FROM copies WHERE book=? AND status='available' "
                        "AND id NOT IN (SELECT active_copy FROM loans WHERE active_copy IS NOT NULL) "
                        "AND id NOT IN (SELECT copy FROM holds WHERE copy IS NOT NULL) ORDER BY id LIMIT 1",{h[1].toInt()});
        if(copy.isValid())
            query("UPDATE holds SET copy=?,expires=TIMESTAMPADD(HOUR,?,NOW()) WHERE id=?",{copy,h[2].toInt(),h[0].toInt()});
    }
}

void circulate(const Object &p, int user, bool admin, const Array &r) {
    auto op=p["op"].toString();
    if(admin && op=="borrow") {
        user=number(p,"readerId");
        if(!first("SELECT id FROM users WHERE id=? AND role='reader' AND active=1",{user}).isValid())
            throw Failure{"请选择有效的读者账号"};
    }
    if(op=="return") {
        QString sql="UPDATE loans l JOIN users u ON u.id=l.reader JOIN reader_types rt ON rt.id=u.type_id "
                    "SET l.returned=NOW(),l.fine=GREATEST(DATEDIFF(NOW(),l.due),0)*rt.fine_per_day "
                    "WHERE l.id=? AND l.returned IS NULL";
        QVariantList args{number(p,"id")};
        if(!admin) {
            sql+=" AND l.reader=?";
            args.append(user);
        }
        if(query(sql,args).numRowsAffected()!=1) throw Failure{"找不到可归还的借阅记录"};
    } else {
        int id=number(p,"id");
        auto type=rows("SELECT rt.max_books,rt.loan_days,rt.renew_count,rt.renew_days FROM users u JOIN reader_types rt ON rt.id=u.type_id WHERE u.id=?",{user});
        auto t=type.isEmpty()?Array{}:type.first().toArray();
        int maxBooks = t.isEmpty()?r[0].toInt():t[0].toInt();
        int loanDays = t.isEmpty()?r[1].toInt():t[1].toInt();
        int renewCount = t.isEmpty()?r[2].toInt():t[2].toInt();
        int renewDays = t.isEmpty()?r[3].toInt():t[3].toInt();
        if(op=="borrow" || op=="reserve") {
            auto bookState=first("SELECT active FROM books WHERE id=?",{id});
            if(!bookState.isValid() || bookState.toInt()==0) throw Failure{"该书目不存在或已注销"};
            if(!first("SELECT active FROM users WHERE id=?",{user}).toInt()) throw Failure{"账号已停用"};
            if(first("SELECT l.id FROM loans l JOIN copies c ON c.id=l.copy WHERE l.reader=? AND c.book=? AND l.returned IS NULL LIMIT 1",{user,id}).isValid())
                throw Failure{"已借阅该书，请先归还"};
            auto free=first("SELECT id FROM copies WHERE book=? AND status='available' "
                            "AND id NOT IN (SELECT active_copy FROM loans WHERE active_copy IS NOT NULL) "
                            "AND id NOT IN (SELECT copy FROM holds WHERE copy IS NOT NULL) ORDER BY id LIMIT 1",{id});
            auto hold=query("SELECT id,copy FROM holds WHERE book=? AND reader=?",{id,user});
            bool reserved=hold.next();
            if(op=="reserve") {
                if(reserved || free.isValid() || !first("SELECT id FROM copies WHERE book=? AND status='available' LIMIT 1",{id}).isValid())
                    throw Failure{"已有预约、有可借册或尚未入藏"};
                query("INSERT INTO holds(reader,book) VALUES(?,?)",{user,id});
            } else {
                auto copy=reserved && !hold.value(1).isNull()?hold.value(1):free;
                if(!copy.isValid()) throw Failure{"暂无可借馆藏"};
                if(first("SELECT COUNT(*) FROM loans WHERE reader=? AND returned IS NULL",{user}).toInt()>=maxBooks)
                    throw Failure{QString("已达借阅上限（%1 册）").arg(maxBooks)};
                query("INSERT INTO loans(reader,copy,borrowed,due) VALUES(?,?,NOW(),TIMESTAMPADD(DAY,?,NOW()))",{user,copy,loanDays});
                if(reserved) query("DELETE FROM holds WHERE id=?",{hold.value(0)});
            }
        } else if(op=="renew") {
            auto q=query("SELECT c.book,l.due>=NOW(),l.renewals FROM loans l JOIN copies c ON c.id=l.copy WHERE l.id=? AND reader=? AND returned IS NULL",{id,user});
            if(!q.next()) throw Failure{"请选择自己的未归还记录"};
            if(!q.value(1).toBool())
                throw Failure{"该书已逾期，无法续借，请先办理归还"};
            if(q.value(2).toInt()>=renewCount)
                throw Failure{QString("续借次数已达上限（%1 次）").arg(renewCount)};
            if(first("SELECT id FROM holds WHERE book=? AND reader<>? LIMIT 1",{q.value(0),user}).isValid())
                throw Failure{"已有其他读者预约该书，暂无法续借"};
            query("UPDATE loans SET due=TIMESTAMPADD(DAY,?,due),renewals=renewals+1 WHERE id=?",{renewDays,id});
        } else if(op=="cancel") {
            QString sql="DELETE FROM holds WHERE id=?";
            QVariantList args{id};
            if(!admin) { sql+=" AND reader=?"; args.append(user); }
            if(query(sql,args).numRowsAffected()!=1) throw Failure{"预约不存在或已失效"};
        } else throw Failure{"读者操作无效"};
    }
}
