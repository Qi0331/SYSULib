#include "insights.h"
#include <algorithm>

// Called inside the initialization transaction. IDs remain stable across reruns.
void expandCatalog() {
    QFile catalog(":/catalog.tsv");
    if(!catalog.open(QIODevice::ReadOnly)) throw Failure{"无法读取馆藏目录"};
    query("SELECT id FROM rules WHERE id=1 FOR UPDATE");
    QSet<QString> titles, codes;
    for(auto value:rows("SELECT isbn,title FROM books")) {
        auto row=value.toArray();
        codes.insert(row[0].toString().toUpper());
        titles.insert(row[1].toString().trimmed());
    }
    int added=0;
    while(!catalog.atEnd()) {
        auto fields=QString::fromUtf8(catalog.readLine()).trimmed().split('\t');
        if(fields.size()!=4) throw Failure{"馆藏目录格式错误"};
        if(codes.contains(fields[0]) || titles.contains(fields[2])) continue;
        auto book=query("INSERT INTO books(isbn,category,title,author) VALUES(?,?,?,?)",
                        {fields[0],fields[1],fields[2],fields[3]}).lastInsertId();
        query("INSERT INTO copies(book) VALUES(?),(?)",{book,book});
        ++added;
    }
    QTextStream(stderr)<<"Catalog: "<<added<<" new titles, "<<added*2<<" new copies"<<Qt::endl;
}

void addRecommendations(Object &view) {
    const auto books=view["books"].toArray();
    QHash<int,QString> categories;
    QHash<QString,int> preference;
    QSet<int> excluded;
    for(auto value:books) {
        auto book=value.toArray();
        categories.insert(book[0].toInt(),book[6].toString());
    }
    for(auto value:view["loans"].toArray()) {
        int id=value.toArray()[10].toInt();
        excluded.insert(id);
        ++preference[categories.value(id)];
    }
    for(auto value:view["holds"].toArray()) excluded.insert(value.toArray()[5].toInt());
    QHash<int,int> loanCounts, favCounts, searchCounts, hotScore;
    for(auto value:rows("SELECT c.book,COUNT(*) FROM loans l JOIN copies c ON c.id=l.copy GROUP BY c.book")) {
        auto row=value.toArray();
        loanCounts.insert(row[0].toInt(),row[1].toInt());
    }
    for(auto value:rows("SELECT book_id,COUNT(*) FROM favorites GROUP BY book_id")) {
        auto row=value.toArray();
        favCounts.insert(row[0].toInt(),row[1].toInt());
    }
    for(auto value:rows("SELECT id,COALESCE(search_hits,0) FROM books")) {
        auto row=value.toArray();
        searchCounts.insert(row[0].toInt(),row[1].toInt());
    }
    QList<int> trending;
    for(auto value:books) {
        auto book=value.toArray();
        int id=book[0].toInt();
        int lc=loanCounts.value(id), fc=favCounts.value(id), sc=searchCounts.value(id);
        int score=lc*3 + fc*2 + sc;
        hotScore.insert(id,score);
        if(book[9].toInt() && book[4].toInt()>0 && score>0)
            trending.append(id);
    }
    std::stable_sort(trending.begin(),trending.end(),[&](int a,int b){
        if(hotScore.value(a)!=hotScore.value(b)) return hotScore.value(a)>hotScore.value(b);
        return loanCounts.value(a)>loanCounts.value(b);
    });
    Array hot;
    for(int id:trending.mid(0,10))
        hot.append(QJsonValue(Array{id, hotScore.value(id), loanCounts.value(id), favCounts.value(id), searchCounts.value(id)}));
    view["hotBooks"]=hot;

    QList<int> candidates;
    for(auto value:books) {
        auto book=value.toArray();
        int id=book[0].toInt();
        if(book[9].toInt() && book[5].toInt()>0 && !excluded.contains(id)) candidates.append(id);
    }
    auto score=[&](int id) {
        return std::make_pair(preference.value(categories.value(id)),hotScore.value(id));
    };
    std::stable_sort(candidates.begin(),candidates.end(),[&](int a,int b){return score(a)>score(b);});
    // Diversify equally relevant titles before filling remaining slots.
    Array picks;
    QSet<QString> shown;
    for(int id:candidates) {
        QString category=categories.value(id);
        if(shown.contains(category) && !preference.value(category)) continue;
        shown.insert(category);
        picks.append(id);
        if(picks.size()==6) break;
    }
    for(int id:candidates) {
        if(picks.size()==6) break;
        if(!picks.contains(id)) picks.append(id);
    }
    QString reason="本馆推荐";
    if(!picks.isEmpty()) {
        QString category=categories.value(picks.first().toInt());
        if(preference.value(category)) reason="根据你借过的「"+category+"」图书推荐";
    }
    view["recommendations"]=picks;
    view["recommendationTitle"]=reason;
}

void addAnalytics(Object &view) {
    const auto today=QDate::fromString(first("SELECT DATE_FORMAT(NOW(),'%Y-%m-%d')").toString(),Qt::ISODate);
    QMap<QString,int> months;
    for(int i=5;i>=0;--i) months.insert(today.addMonths(-i).toString("yyyy-MM"),0);
    for(auto value:rows("SELECT DATE_FORMAT(borrowed,'%Y-%m'), COUNT(*) FROM loans WHERE borrowed>=TIMESTAMPADD(MONTH,-6,NOW()) GROUP BY DATE_FORMAT(borrowed,'%Y-%m')")) {
        auto r=value.toArray();
        QString m=r[0].toString();
        if(months.contains(m)) months[m]=r[1].toInt();
    }
    Array trend, shares;
    for(auto it=months.cbegin();it!=months.cend();++it) trend.append(QJsonValue(Array{it.key(),it.value()}));
    for(auto value:rows("SELECT COALESCE(NULLIF(TRIM(b.category),''),'未分类'), COUNT(*) FROM loans l JOIN copies c ON c.id=l.copy JOIN books b ON b.id=c.book GROUP BY COALESCE(NULLIF(TRIM(b.category),''),'未分类') ORDER BY COUNT(*) DESC")) {
        auto r=value.toArray();
        shares.append(QJsonValue(Array{r[0].toString(),r[1].toInt()}));
    }
    view["monthly"]=trend;
    view["categoryLoans"]=shares;

    // 7x6 Weekday (Mon=0..Sun=6) x Time-slot (08-10,10-12,12-14,14-16,16-18,18-22) borrowing heatmap
    int heat[7][6]={};
    for(auto value:rows("SELECT WEEKDAY(borrowed), HOUR(borrowed) FROM loans")) {
        auto r=value.toArray();
        int wd=r[0].toInt();
        int hr=r[1].toInt();
        if(wd<0 || wd>6) continue;
        int slot=-1;
        if(hr>=8 && hr<10) slot=0;
        else if(hr>=10 && hr<12) slot=1;
        else if(hr>=12 && hr<14) slot=2;
        else if(hr>=14 && hr<16) slot=3;
        else if(hr>=16 && hr<18) slot=4;
        else if(hr>=18 && hr<=23) slot=5;
        else slot=0;
        if(slot>=0 && slot<6) ++heat[wd][slot];
    }
    Array heatmap;
    for(int d=0;d<7;++d) {
        Array row;
        for(int s=0;s<6;++s) row.append(heat[d][s]);
        heatmap.append(row);
    }
    view["heatmap"]=heatmap;

    // Collection circulation rate & idle books (0 loans in past 365 days)
    QSet<int> borrowedYear;
    for(auto value:rows("SELECT DISTINCT c.book FROM loans l JOIN copies c ON c.id=l.copy WHERE l.borrowed>=TIMESTAMPADD(DAY,-365,NOW())"))
        borrowedYear.insert(value.toArray()[0].toInt());
    int totalActive=0;
    Array idleBooks;
    for(auto value:view["books"].toArray()) {
        auto b=value.toArray();
        if(!b[9].toInt() || b[4].toInt()<=0) continue;
        ++totalActive;
        int bid=b[0].toInt();
        if(!borrowedYear.contains(bid) && idleBooks.size()<20) {
            idleBooks.append(QJsonValue(Array{bid, b[1], b[2], b[3], b[6], b[4]}));
        }
    }
    int activeBorrowed=0;
    for(auto value:view["books"].toArray()) {
        auto b=value.toArray();
        if(b[9].toInt() && b[4].toInt()>0 && borrowedYear.contains(b[0].toInt())) ++activeBorrowed;
    }
    int idleCount=qMax(0,totalActive-activeBorrowed);
    double rate=totalActive>0 ? (100.0*activeBorrowed/totalActive) : 0.0;
    view["circulation"]=Object{
        {"totalActive",totalActive},
        {"borrowedYear",activeBorrowed},
        {"idleCount",idleCount},
        {"ratePercent",qRound(rate*10)/10.0},
        {"idleBooks",idleBooks}
    };

    // Reader search hotspots & zero-result acquisition suggestions
    auto topKeywords=rows("SELECT keyword, COUNT(*), ROUND(AVG(result_count),1) FROM search_logs GROUP BY keyword ORDER BY COUNT(*) DESC, MAX(id) DESC LIMIT 12");
    auto missingKeywords=rows("SELECT keyword, COUNT(*) FROM search_logs WHERE result_count=0 GROUP BY keyword ORDER BY COUNT(*) DESC, MAX(id) DESC LIMIT 10");
    view["searchInsights"]=Object{
        {"topKeywords",topKeywords},
        {"missingKeywords",missingKeywords}
    };
}
