#include "theme.h"
#include "campus_ui.h"
#include "common/library_api.h"
#include "common/csv_utils.h"
#include "ui/heatmap_widget.h"

class Admin : public QMainWindow {
    QString token;
    bool switchRequested=false;
    AsyncClient *asyncApi=new AsyncClient(this);
    StatusLight *statusLight=new StatusLight;
    QLabel *navConnBadge=new QLabel("● 已连服务端");
    QList<QPushButton*> navButtons;
    ReconnectBanner *connBanner=new ReconnectBanner;
    HeatmapWidget *heatmap=new HeatmapWidget;
    QLabel *heatInsight=new QLabel("加载中…");
    QLabel *circSummary=new QLabel("加载中…");
    QListWidget *idleList=new QListWidget;
    QListWidget *topSearchList=new QListWidget;
    QListWidget *missingSearchList=new QListWidget;
    Object snapshot;
    QStackedWidget *stack=new QStackedWidget;

    qint64 lastVersion=0;
    bool pollInFlight=false;
    bool refreshInFlight=false;
    QTimer *pollTimer=new QTimer(this);

    // Per-page filter controls
    QLineEdit *booksSearch=nullptr;
    QComboBox *booksCat=nullptr;
    QComboBox *booksState=nullptr;
    QLabel *booksCountLabel=nullptr;

    QLineEdit *loansSearch=nullptr;
    QComboBox *loansState=nullptr;
    QLabel *loansCountLabel=nullptr;

    QLineEdit *holdsSearch=nullptr;
    QLabel *holdsCountLabel=nullptr;

    QLineEdit *usersSearch=nullptr;
    QComboBox *usersState=nullptr;

    QLineEdit *statsSearch=nullptr;
    QLineEdit *auditSearch=nullptr;

    QMap<QString,QTableWidget*> tables;
    QMap<QString,QLabel*> kpiValues;
    QMap<QString,QList<QPushButton*>> selections;

    QGridLayout *months=new QGridLayout;
    QGridLayout *categories=new QGridLayout;
    QGridLayout *popular=new QGridLayout;

    void goPage(int index) {
        if(index<0 || index>=stack->count()) return;
        stack->setCurrentIndex(index);
        for(int i=0;i<navButtons.size();++i) {
            bool on=(i==index);
            navButtons[i]->setStyleSheet(on
                ? "QPushButton { background:transparent; color:#ffffff; border:0; border-bottom:2px solid #e2bf79; border-radius:0; padding:8px 4px; font-weight:bold; font-size:9.5pt; }"
                : "QPushButton { background:transparent; color:rgba(232,244,238,205); border:0; border-bottom:2px solid transparent; border-radius:0; padding:8px 4px; font-size:9.5pt; }"
                  "QPushButton:hover { color:#ffffff; }");
        }
    }

    QWidget *chartPanel(QString title,QGridLayout *grid) {
        auto panel=new QFrame;
        panel->setObjectName("kpi");
        auto box=new QVBoxLayout(panel);
        auto heading=new QLabel(title);
        heading->setObjectName("heading");
        box->addWidget(heading);
        auto scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setMinimumHeight(190);
        auto content=new QWidget;
        content->setLayout(grid);
        grid->setColumnStretch(1,1);
        grid->setAlignment(Qt::AlignTop);
        grid->setVerticalSpacing(9);
        scroll->setWidget(content);
        box->addWidget(scroll);
        return panel;
    }

    void drawBars(QGridLayout *grid,const QJsonArray &rows,bool share) {
        while(auto item=grid->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        int total=0,maximum=0;
        for(auto value:rows) {
            int count=value.toArray()[1].toInt();
            total+=count;
            maximum=qMax(maximum,count);
        }
        if(rows.isEmpty()) grid->addWidget(new QLabel("暂无借阅记录"),0,0);
        for(int i=0;i<rows.size();++i) {
            auto row=rows[i].toArray();
            auto name=new QLabel;
            name->setTextFormat(Qt::PlainText);
            name->setText(name->fontMetrics().elidedText(row[0].toString(),Qt::ElideRight,105));
            name->setToolTip(row[0].toString());
            int count=row[1].toInt();
            auto bar=new QProgressBar;
            bar->setRange(0,qMax(1,share?total:maximum));
            bar->setValue(count);
            bar->setTextVisible(false);
            bar->setFixedHeight(10);
            QString text=QString("%1 次").arg(count);
            if(share && total) text+=QString("  ·  %1%").arg(100.0*count/total,0,'f',1);
            grid->addWidget(name,i,0);
            grid->addWidget(bar,i,1);
            grid->addWidget(new QLabel(text),i,2,Qt::AlignRight);
        }
    }

    void showPopularBooks(const QJsonArray &stats) {
        while(auto item=popular->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        int maximum=0;
        if(!stats.isEmpty()) {
            auto firstRow=stats.first().toArray();
            maximum=firstRow.size()>5 ? firstRow[5].toInt() : firstRow[2].toInt();
        }
        if(maximum==0) {
            popular->addWidget(new QLabel("暂无热度记录"),0,0,1,3);
            return;
        }
        for(int i=0;i<qMin(5,int(stats.size()));++i) {
            auto book=stats[i].toArray();
            int loans=book[2].toInt();
            int favs=book.size()>3 ? book[3].toInt() : 0;
            int searches=book.size()>4 ? book[4].toInt() : 0;
            int score=book.size()>5 ? book[5].toInt() : loans*3;
            if(score==0) break;
            auto title=new QLabel;
            title->setTextFormat(Qt::PlainText);
            title->setText(QString("%1    %2").arg(i+1).arg(title->fontMetrics().elidedText(book[0].toString(),Qt::ElideRight,220)));
            title->setToolTip(QString("%1 · ISBN %2\n借阅 %3 次 · 收藏 %4 次 · 搜索/查看 %5 次 · 综合热度 %6")
                                  .arg(book[0].toString(),book[1].toString()).arg(loans).arg(favs).arg(searches).arg(score));
            auto bar=new QProgressBar;
            bar->setRange(0,maximum);
            bar->setValue(score);
            bar->setTextVisible(false);
            bar->setFixedHeight(12);
            auto metric=new QLabel(QString("热度 %1（借 %2 · 藏 %3 · 搜 %4）").arg(score).arg(loans).arg(favs).arg(searches));
            metric->setStyleSheet("color:#2e554a; font-size:9pt;");
            popular->addWidget(title,i,0);
            popular->addWidget(bar,i,1);
            popular->addWidget(metric,i,2,Qt::AlignRight);
        }
    }

    void updateSelectionButtons(const QString &key) {
        auto t=tables.value(key);
        bool hasSel = t && t->currentRow()>=0;
        for(auto b:selections.value(key)) b->setEnabled(hasSel);
    }

    void fillTable(QTableWidget *table,const QString &key,const QJsonArray &rows,QVector<int> map,
                   std::function<void(int,const QJsonArray&)> decorate={}) {
        if(!table) return;
        QString prevId;
        int prevRow=table->currentRow();
        if(prevRow>=0 && table->item(prevRow,0)) prevId=table->item(prevRow,0)->text();
        int prevScroll=table->verticalScrollBar()?table->verticalScrollBar()->value():0;

        QSignalBlocker block(table);
        table->setCurrentCell(-1,-1);
        table->setRowCount(0);
        int restoreRow=-1;
        for(const auto &v:rows) {
            auto row=v.toArray();
            int i=table->rowCount();
            table->insertRow(i);
            for(int j=0;j<table->columnCount();++j) {
                int src=j<map.size()?map[j]:j;
                QString text=(src>=0 && src<row.size() && !row[src].isNull())?row[src].toVariant().toString():"—";
                table->setItem(i,j,new QTableWidgetItem(text));
            }
            if(decorate) decorate(i,row);
            if(!prevId.isEmpty() && table->item(i,0) && table->item(i,0)->text()==prevId) restoreRow=i;
        }
        if(restoreRow>=0) {
            table->setCurrentCell(restoreRow, table->isColumnHidden(0) ? 1 : 0);
            table->selectRow(restoreRow);
        }
        if(table->verticalScrollBar()) table->verticalScrollBar()->setValue(prevScroll);
        updateSelectionButtons(key);
    }

    void pollVersion() {
        if(pollInFlight || refreshInFlight) return;
        if(QApplication::activeModalWidget()!=nullptr) return;
        pollInFlight=true;
        asyncApi->send({{"op","version"},{"token",token}},
            [this](const Object &res) {
                pollInFlight=false;
                qint64 ver=res.value("version").toVariant().toLongLong();
                if(ver>0 && ver!=lastVersion) refresh(true);
            },
            [this](const QString &err) {
                pollInFlight=false;
                statusLight->setConnected(false, QString("已断开 %1").arg(libraryEndpointText()));
                navConnBadge->setText("● 连接断开");
                navConnBadge->setToolTip("无法连接服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(236,156,148,54); color:#ffd2ce; border:1px solid rgba(255,180,174,100); border-radius:13px; padding:0 12px; font-size:8.5pt;");
                connBanner->markDisconnected(err);
            });
    }

    void refresh(bool silent=false) {
        if(refreshInFlight) return;
        refreshInFlight=true;
        asyncApi->send({{"op","view"},{"token",token}},
            [this,silent](const Object &next) {
                refreshInFlight=false;
                snapshot=next;
                lastVersion=next.value("version").toVariant().toLongLong();
                render();
                statusLight->setConnected(true, QString("已连 %1").arg(libraryEndpointText()));
                navConnBadge->setText(libraryIsRemote() ? ("● 远程 " + libraryHost()) : "● 已连服务端");
                navConnBadge->setToolTip("当前服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(216,238,228,46); color:#b7eed6; border:1px solid rgba(183,238,214,82); border-radius:13px; padding:0 12px; font-size:8.5pt;");
                connBanner->markConnected();
                if(!silent) statusBar()->showMessage("数据已同步", 3000);
                else statusBar()->showMessage("已自动同步最新数据", 2000);
            },
            [this](const QString &err) {
                refreshInFlight=false;
                statusLight->setConnected(false, QString("已断开 %1").arg(libraryEndpointText()));
                navConnBadge->setText("● 连接断开");
                navConnBadge->setToolTip("无法连接服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(236,156,148,54); color:#ffd2ce; border:1px solid rgba(255,180,174,100); border-radius:13px; padding:0 12px; font-size:8.5pt;");
                connBanner->markDisconnected(err);
                statusBar()->showMessage("连接断开：" + err, 5000);
            });
    }

    void renderBooksTable() {
        auto books=snapshot["books"].toArray();
        // Refresh category filter options while preserving user choice
        if(booksCat) {
            QString cur=booksCat->currentText();
            QSet<QString> cats;
            for(const auto &v:books) {
                QString c=v.toArray()[6].toString().trimmed();
                cats.insert(c.isEmpty()?"未分类":c);
            }
            QStringList sorted=cats.values();
            std::sort(sorted.begin(),sorted.end());
            QSignalBlocker blk(booksCat);
            booksCat->clear();
            booksCat->addItem("全部分类");
            booksCat->addItems(sorted);
            int idx=booksCat->findText(cur);
            booksCat->setCurrentIndex(idx>=0?idx:0);
        }
        QString kw=booksSearch?booksSearch->text().trimmed().toLower():QString();
        QString cat=(booksCat && booksCat->currentIndex()>0)?booksCat->currentText():QString();
        int stIdx=booksState?booksState->currentIndex():0; // 0全部 1正常 2可借 3已注销

        QJsonArray filtered;
        for(const auto &v:books) {
            auto row=v.toArray();
            bool active=row[9].toInt()!=0;
            int avail=row[5].toInt();
            QString rc=row[6].toString().trimmed();
            if(rc.isEmpty()) rc="未分类";
            if(!cat.isEmpty() && rc!=cat) continue;
            if(stIdx==1 && !active) continue;
            if(stIdx==2 && (!active || avail<=0)) continue;
            if(stIdx==3 && active) continue;
            if(!kw.isEmpty()) {
                QString hay=(row[1].toString()+" "+row[2].toString()+" "+row[3].toString()+" "+rc+" "+row[7].toString()).toLower();
                if(!hay.contains(kw)) continue;
            }
            filtered.append(v);
        }
        if(booksCountLabel)
            booksCountLabel->setText(QString("显示 %1 / %2 种书目").arg(filtered.size()).arg(books.size()));

        fillTable(tables.value("books"),"books",filtered,{0,1,2,3,6,7,8,-1,-1},[this](int i,const QJsonArray &row){
            auto t=tables["books"];
            bool active=row[9].toInt()!=0;
            if(row[6].toString().trimmed().isEmpty()) t->item(i,4)->setText("未分类");
            if(row[7].toString().trimmed().isEmpty()) t->item(i,5)->setText("—");
            t->item(i,6)->setText(row[8].toInt()==0?"—":QString::number(row[8].toInt()));
            t->item(i,6)->setTextAlignment(Qt::AlignCenter);
            t->item(i,7)->setText(QString("%1 / %2").arg(row[5].toInt()).arg(row[4].toInt()));
            t->item(i,7)->setTextAlignment(Qt::AlignCenter);
            t->item(i,8)->setText(active?"正常":"已注销");
            t->item(i,8)->setTextAlignment(Qt::AlignCenter);
            t->item(i,8)->setForeground(active?QColor("#178a5b"):QColor("#9aa39e"));
            if(!active) for(int c=0;c<t->columnCount();++c) t->item(i,c)->setForeground(QColor("#9aa39e"));
        });
    }

    void renderLoansTable() {
        auto loans=snapshot["loans"].toArray();
        QString kw=loansSearch?loansSearch->text().trimmed().toLower():QString();
        int stIdx=loansState?loansState->currentIndex():0; // 0全部 1在借中 2已逾期 3未缴罚金 4已归还
        QJsonArray filtered;
        for(const auto &v:loans) {
            auto row=v.toArray();
            QString status=row[8].toString();
            bool returned=!row[6].isNull();
            double fine=row[9].toDouble();
            bool paid=row.size()>11 && row[11].toInt()!=0;
            if(stIdx==1 && returned) continue;
            if(stIdx==2 && status!="已逾期") continue;
            if(stIdx==3 && !(fine>0.001 && !paid)) continue;
            if(stIdx==4 && !returned) continue;
            if(!kw.isEmpty()) {
                QString hay=(QString::number(row[0].toInt())+" "+row[1].toString()+" "+row[2].toString()+" "+QString::number(row[3].toInt())+" "+status).toLower();
                if(!hay.contains(kw)) continue;
            }
            filtered.append(v);
        }
        if(loansCountLabel)
            loansCountLabel->setText(QString("当前视图 %1 / %2 条（导出 CSV 支持全量历史）").arg(filtered.size()).arg(loans.size()));

        fillTable(tables.value("loans"),"loans",filtered,{0,1,2,3,4,5,8,-1},[this](int i,const QJsonArray &row){
            auto t=tables["loans"];
            QString status=row[8].toString();
            double fine=row[9].toDouble();
            bool paid=row.size()>11 && row[11].toInt()!=0;
            if(status=="已逾期") t->item(i,6)->setForeground(QColor("#b84131"));
            else if(status=="即将到期") t->item(i,6)->setForeground(QColor("#9a621a"));
            else if(status=="借阅中") t->item(i,6)->setForeground(QColor("#178a5b"));
            if(fine>0.001) {
                t->item(i,7)->setText(paid?QString("¥%1（已结清）").arg(fine,0,'f',2):QString("¥%1（未缴）").arg(fine,0,'f',2));
                t->item(i,7)->setForeground(paid?QColor("#178a5b"):QColor("#b84131"));
            } else {
                t->item(i,7)->setText("—");
            }
        });
    }

    void renderHoldsTable() {
        auto holds=snapshot["holds"].toArray();
        QString kw=holdsSearch?holdsSearch->text().trimmed().toLower():QString();
        QJsonArray filtered;
        for(const auto &v:holds) {
            auto row=v.toArray();
            if(!kw.isEmpty()) {
                QString hay=(QString::number(row[0].toInt())+" "+row[1].toString()+" "+row[2].toString()).toLower();
                if(!hay.contains(kw)) continue;
            }
            filtered.append(v);
        }
        if(holdsCountLabel)
            holdsCountLabel->setText(QString("当前预约 %1 条").arg(filtered.size()));

        fillTable(tables.value("holds"),"holds",filtered,{0,1,2,3,4,6,-1},[this](int i,const QJsonArray &row){
            auto t=tables["holds"];
            bool arrived=!row[3].isNull();
            t->item(i,3)->setText(arrived?QString("册 #%1").arg(row[3].toInt()):"排队等候");
            t->item(i,4)->setText(arrived?row[4].toString():"—");
            t->item(i,6)->setText(arrived?"已到书待领取":"排队中");
            t->item(i,6)->setForeground(arrived?QColor("#178a5b"):QColor("#9a621a"));
            t->item(i,0)->setData(Qt::UserRole, row);
        });
    }

    void renderUsersTable() {
        auto users=snapshot["users"].toArray();
        QString kw=usersSearch?usersSearch->text().trimmed().toLower():QString();
        int stIdx=usersState?usersState->currentIndex():0; // 0全部 1正常 2已注销
        QJsonArray filtered;
        for(const auto &v:users) {
            auto row=v.toArray();
            bool active=row[4].toInt()!=0;
            if(stIdx==1 && !active) continue;
            if(stIdx==2 && active) continue;
            if(!kw.isEmpty()) {
                QString hay=(row[1].toString()+" "+row[2].toString()+" "+row[5].toString()).toLower();
                if(!hay.contains(kw)) continue;
            }
            filtered.append(v);
        }
        fillTable(tables.value("users"),"users",filtered,{0,1,2,5,6,-1},[this](int i,const QJsonArray &row){
            auto t=tables["users"];
            bool active=row[4].toInt()!=0;
            t->item(i,2)->setText(row[2].toString()=="admin"?"馆员":"读者");
            int onLoan=row.size()>6?row[6].toInt():0;
            t->item(i,4)->setText(QString("%1 册").arg(onLoan));
            t->item(i,4)->setTextAlignment(Qt::AlignCenter);
            t->item(i,5)->setText(active?"正常":"已注销");
            t->item(i,5)->setTextAlignment(Qt::AlignCenter);
            t->item(i,5)->setForeground(active?QColor("#178a5b"):QColor("#b84131"));
            if(!active) for(int c=0;c<t->columnCount();++c) t->item(i,c)->setForeground(QColor("#9aa39e"));
            t->item(i,0)->setData(Qt::UserRole, row);
        });
    }

    void renderStatsTable() {
        auto stats=snapshot["stats"].toArray();
        QString kw=statsSearch?statsSearch->text().trimmed().toLower():QString();
        QJsonArray filtered;
        for(const auto &v:stats) {
            auto row=v.toArray();
            if(!kw.isEmpty()) {
                QString hay=(row[0].toString()+" "+row[1].toString()).toLower();
                if(!hay.contains(kw)) continue;
            }
            filtered.append(v);
        }
        fillTable(tables.value("stats"),"stats",filtered,{0,1,2,3,4,5},[this](int i,const QJsonArray &row){
            Q_UNUSED(row)
            auto t=tables["stats"];
            for(int c=2;c<=5;++c) t->item(i,c)->setTextAlignment(Qt::AlignCenter);
            t->item(i,5)->setForeground(QColor("#116953"));
            auto f=t->item(i,5)->font();
            f.setBold(true);
            t->item(i,5)->setFont(f);
        });
    }

    void renderAuditTable() {
        auto audit=snapshot["audit"].toArray();
        QString kw=auditSearch?auditSearch->text().trimmed().toLower():QString();
        QJsonArray filtered;
        for(const auto &v:audit) {
            auto row=v.toArray();
            if(!kw.isEmpty()) {
                QString hay=(row[0].toString()+" "+row[1].toString()+" "+row[2].toString()+" "+row[3].toString()+" "+row[4].toString()).toLower();
                if(!hay.contains(kw)) continue;
            }
            filtered.append(v);
        }
        fillTable(tables.value("audit"),"audit",filtered,{0,1,2,3,4},{});
    }

    void render() {
        auto books=snapshot["books"].toArray();
        auto loans=snapshot["loans"].toArray();
        auto users=snapshot["users"].toArray();
        auto types=snapshot["types"].toArray();

        int onLoan=0, overdue=0, copies=0;
        for(const auto &v:books) { auto b=v.toArray(); copies+=b[4].toInt(); }
        for(const auto &v:loans) {
            auto l=v.toArray();
            if(l[6].isNull()) { ++onLoan; if(l[8].toString()=="已逾期") ++overdue; }
        }
        int readerCount=0;
        for(const auto &v:users) if(v.toArray()[2].toString()=="reader") ++readerCount;

        if(kpiValues.contains("books")) kpiValues["books"]->setText(QString::number(books.size()));
        if(kpiValues.contains("copies")) kpiValues["copies"]->setText(QString::number(copies));
        if(kpiValues.contains("loans")) kpiValues["loans"]->setText(QString::number(onLoan));
        if(kpiValues.contains("overdue")) kpiValues["overdue"]->setText(QString::number(overdue));
        if(kpiValues.contains("readers")) kpiValues["readers"]->setText(QString::number(readerCount));

        drawBars(months,snapshot["monthly"].toArray(),false);
        drawBars(categories,snapshot["categoryLoans"].toArray(),true);
        heatmap->setData(snapshot["heatmap"].toArray());
        heatInsight->setText(heatmap->insightText());
        {
            auto circ=snapshot["circulation"].toObject();
            int tot=circ["totalActive"].toInt(), bor=circ["borrowedYear"].toInt(), idle=circ["idleCount"].toInt();
            double pct=circ["ratePercent"].toDouble();
            circSummary->setText(QString("近一年馆藏流通率：<b>%1%</b>（活跃 %2 / %3 种 · 零借阅冷门书 <b>%4</b> 种）")
                                     .arg(pct,0,'f',1).arg(bor).arg(tot).arg(idle));
            idleList->clear();
            auto idles=circ["idleBooks"].toArray();
            if(idles.isEmpty()) idleList->addItem("全部在架书目近一年均有借阅记录");
            for(const auto &iv:idles) {
                auto b=iv.toArray();
                idleList->addItem(QString("《%1》 · %2（%3 · %4 册）").arg(b[2].toString(),b[3].toString(),b[4].toString()).arg(b[5].toInt()));
            }
        }
        {
            auto si=snapshot["searchInsights"].toObject();
            topSearchList->clear();
            auto tops=si["topKeywords"].toArray();
            if(tops.isEmpty()) topSearchList->addItem("暂无读者搜索词记录（读者检索后自动采集）");
            for(const auto &tv:tops) {
                auto r=tv.toArray();
                topSearchList->addItem(QString("「%1」 · 搜索 %2 次（均命中 %3 本）").arg(r[0].toString()).arg(r[1].toInt()).arg(r[2].toDouble(),0,'f',1));
            }
            missingSearchList->clear();
            auto miss=si["missingKeywords"].toArray();
            if(miss.isEmpty()) missingSearchList->addItem("暂无零结果缺书词（馆藏覆盖良好）");
            for(const auto &mv:miss) {
                auto r=mv.toArray();
                missingSearchList->addItem(QString("「%1」 · 零结果搜索 %2 次（建议采编）").arg(r[0].toString()).arg(r[1].toInt()));
            }
        }
        showPopularBooks(snapshot["stats"].toArray());
        renderStatsTable();
        renderAuditTable();
        renderBooksTable();
        renderLoansTable();
        renderHoldsTable();
        renderUsersTable();

        if(tables.contains("types")) {
            fillTable(tables["types"],"types",types,{0,1,2,3,4,5,6,7},[this](int i,const QJsonArray &row){
                auto t=tables["types"];
                t->item(i,6)->setText(QString::number(row[6].toDouble(),'f',2));
                for(int c=2;c<=7;++c) t->item(i,c)->setTextAlignment(Qt::AlignCenter);
            });
        }
    }

    QJsonArray findBookById(int bid) const {
        for(const auto &v:snapshot["books"].toArray()) {
            auto r=v.toArray();
            if(r[0].toInt()==bid) return r;
        }
        return {};
    }

    void lendDialog(int presetBookId=0) {
        QStringList readerLabels, readerIds;
        for(const auto &v:snapshot["users"].toArray()) {
            auto u=v.toArray();
            if(u[2].toString()=="reader" && u[4].toInt()!=0) {
                readerLabels << QString("%1（%2 · 在借 %3 册）").arg(u[1].toString(),u[5].toString()).arg(u.size()>6?u[6].toInt():0);
                readerIds << QString::number(u[0].toInt());
            }
        }
        if(readerIds.isEmpty()) throw Failure{"当前没有可用的正常读者账号"};

        QDialog dlg(this);
        dlg.setWindowTitle("馆员办理借出");
        dlg.setMinimumWidth(520);
        auto v=new QVBoxLayout(&dlg);
        v->setContentsMargins(26,22,26,22);
        v->setSpacing(12);
        auto h=new QLabel("馆员代办借书");
        h->setObjectName("heading");
        v->addWidget(h);

        auto formLay=new QFormLayout;
        formLay->setVerticalSpacing(12);
        auto readerCombo=new QComboBox;
        readerCombo->addItems(readerLabels);
        formLay->addRow("借阅读者", readerCombo);

        auto filterEdit=new QLineEdit;
        filterEdit->setPlaceholderText("输入书名 / ISBN / 作者快速筛选可借书目…");
        formLay->addRow("检索书目", filterEdit);

        auto bookCombo=new QComboBox;
        formLay->addRow("选择书目", bookCombo);
        v->addLayout(formLay);

        QVector<int> bookIds;
        auto refillBooks=[&](const QString &kw){
            bookCombo->clear();
            bookIds.clear();
            QString low=kw.trimmed().toLower();
            int presetIdx=-1;
            for(const auto &bv:snapshot["books"].toArray()) {
                auto b=bv.toArray();
                if(b[9].toInt()==0 || b[4].toInt()<=0) continue;
                int bid=b[0].toInt();
                if(!low.isEmpty()) {
                    QString hay=(b[1].toString()+" "+b[2].toString()+" "+b[3].toString()).toLower();
                    if(!hay.contains(low)) continue;
                }
                QString label=QString("《%1》 · %2（ISBN %3 · 在架 %4/%5）")
                                  .arg(b[2].toString(),b[3].toString(),b[1].toString()).arg(b[5].toInt()).arg(b[4].toInt());
                if(bid==presetBookId) presetIdx=bookIds.size();
                bookIds.append(bid);
                bookCombo->addItem(label);
            }
            if(presetIdx>=0) bookCombo->setCurrentIndex(presetIdx);
        };
        refillBooks({});
        connect(filterEdit,&QLineEdit::textChanged,&dlg,refillBooks);

        auto tip=new QLabel("说明：若该读者已有预约到书记录，将自动优先领取其保留馆藏册。");
        tip->setStyleSheet("color:#5a756c; font-size:8.8pt;");
        tip->setWordWrap(true);
        v->addWidget(tip);

        QDialogButtonBox btns(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        btns.button(QDialogButtonBox::Ok)->setText("确认借出");
        btns.button(QDialogButtonBox::Cancel)->setText("取消");
        connect(&btns,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(&btns,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        v->addWidget(&btns);
        if(dlg.exec()!=QDialog::Accepted) return;
        if(bookCombo->currentIndex()<0 || bookCombo->currentIndex()>=bookIds.size())
            throw Failure{"请选择要借出的书目"};

        int rid=readerIds[readerCombo->currentIndex()].toInt();
        int bid=bookIds[bookCombo->currentIndex()];
        auto res=request({{"op","borrow"},{"token",token},{"id",bid},{"readerId",rid}});
        refresh();
        QString due=res.value("due").toString();
        QString msg=QString("已成功办理借出！\n读者：%1\n书目：%2")
                        .arg(readerCombo->currentText(), bookCombo->currentText());
        if(!due.isEmpty()) msg += "\n应还日期：" + due;
        QMessageBox::information(this,"借出成功",msg);
    }

    void editMediaDialog(int bookId) {
        auto b=findBookById(bookId);
        if(b.isEmpty()) throw Failure{"未找到对应书目"};
        auto cur=snapshot["media"].toObject().value(QString::number(bookId)).toObject();

        QDialog dlg(this);
        dlg.setWindowTitle("编辑封面与简介 · " + b[2].toString());
        dlg.setMinimumWidth(520);
        auto v=new QVBoxLayout(&dlg);
        v->setContentsMargins(26,22,26,22);
        v->setSpacing(12);
        auto h=new QLabel("《" + b[2].toString() + "》");
        h->setObjectName("heading");
        v->addWidget(h);

        auto introEdit=new QPlainTextEdit(cur.value("intro").toString());
        introEdit->setPlaceholderText("输入图书内容简介（最多 2000 字）…");
        introEdit->setMinimumHeight(130);
        v->addWidget(new QLabel("图书简介："));
        v->addWidget(introEdit);

        auto classicChk=new QCheckBox("设为「经典选读」推荐书目");
        classicChk->setChecked(cur.value("classic").toBool());
        v->addWidget(classicChk);

        QByteArray chosenImg;
        auto imgRow=new QHBoxLayout;
        auto imgLbl=new QLabel(cur.value("hasCover").toBool()?"已上传自定义封面（重新选择可替换）":"使用内置默认封面（可选本地 JPG/PNG 上传）");
        imgLbl->setStyleSheet("color:#5a756c; font-size:9pt;");
        auto pickBtn=new QPushButton("选择封面图片…");
        pickBtn->setObjectName("secondary");
        connect(pickBtn,&QPushButton::clicked,&dlg,[&]{
            auto path=QFileDialog::getOpenFileName(&dlg,"选择封面图片",{},"图片 (*.jpg *.jpeg *.png)");
            if(path.isEmpty()) return;
            QImage img(path);
            if(img.isNull()) { QMessageBox::warning(&dlg,"图片无效","无法读取所选图片文件。"); return; }
            QImage scaled=img.scaled(420,560,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            QBuffer buf(&chosenImg);
            buf.open(QIODevice::WriteOnly);
            scaled.save(&buf,"JPEG",86);
            imgLbl->setText(QString("已选择新封面：%1（%2 KB）").arg(QFileInfo(path).fileName()).arg(qMax(1,int(chosenImg.size()/1024))));
        });
        imgRow->addWidget(imgLbl,1);
        imgRow->addWidget(pickBtn);
        v->addLayout(imgRow);

        QDialogButtonBox btns(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        btns.button(QDialogButtonBox::Ok)->setText("保存");
        btns.button(QDialogButtonBox::Cancel)->setText("取消");
        connect(&btns,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(&btns,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        v->addWidget(&btns);
        if(dlg.exec()!=QDialog::Accepted) return;

        Object req{{"op","media"},{"token",token},{"id",bookId},
                   {"intro",introEdit->toPlainText().trimmed()},{"classic",classicChk->isChecked()}};
        if(!chosenImg.isEmpty()) req["image"]=QString::fromLatin1(chosenImg.toBase64());
        request(req);
        refresh();
        QMessageBox::information(this,"保存成功","图书简介与封面配置已保存并同步至全端。");
    }

    void viewCopiesDialog(int bookId) {
        auto b=findBookById(bookId);
        if(b.isEmpty()) throw Failure{"未找到对应书目"};

        QDialog dlg(this);
        dlg.setWindowTitle("馆藏复本明细 · " + b[2].toString());
        dlg.resize(760,460);
        auto v=new QVBoxLayout(&dlg);
        v->setContentsMargins(24,20,24,20);
        v->setSpacing(12);

        auto h=new QLabel(QString("《%1》（ISBN %2）复本列表").arg(b[2].toString(),b[1].toString()));
        h->setObjectName("heading");
        v->addWidget(h);

        auto tbl=new QTableWidget(0,5);
        tbl->setHorizontalHeaderLabels({"复本号","条码","馆藏地","当前流通状态","物理状态"});
        tbl->setSelectionBehavior(QAbstractItemView::SelectRows);
        tbl->setSelectionMode(QAbstractItemView::SingleSelection);
        tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tbl->verticalHeader()->hide();
        tbl->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        v->addWidget(tbl,1);

        auto statusName=[](const QString &s) -> QString {
            if(s=="available") return "在架可借";
            if(s=="borrowed") return "已借出";
            if(s=="held") return "预约保留";
            if(s=="repair") return "维修中";
            if(s=="lost") return "已遗失";
            return s;
        };

        auto reloadRows=[&](){
            tbl->setRowCount(0);
            for(const auto &cv:snapshot["copies"].toArray()) {
                auto c=cv.toArray();
                if(c[1].toInt()!=bookId) continue;
                int i=tbl->rowCount();
                tbl->insertRow(i);
                auto idItem=new QTableWidgetItem(QString::number(c[0].toInt()));
                idItem->setData(Qt::UserRole, c);
                tbl->setItem(i,0,idItem);
                tbl->setItem(i,1,new QTableWidgetItem(c[3].toString()));
                tbl->setItem(i,2,new QTableWidgetItem(c[4].toString()));
                tbl->setItem(i,3,new QTableWidgetItem(statusName(c[2].toString())));
                tbl->setItem(i,4,new QTableWidgetItem(statusName(c[5].toString())));
            }
        };
        reloadRows();

        auto bar=new QHBoxLayout;
        bar->addStretch();
        auto editBtn=new QPushButton("修改选中复本状态 / 馆藏地");
        auto closeBtn=new QPushButton("关闭");
        closeBtn->setObjectName("secondary");
        bar->addWidget(editBtn);
        bar->addWidget(closeBtn);
        v->addLayout(bar);

        connect(closeBtn,&QPushButton::clicked,&dlg,&QDialog::accept);
        connect(editBtn,&QPushButton::clicked,&dlg,[&]{
            int r=tbl->currentRow();
            if(r<0) { QMessageBox::information(&dlg,"提示","请先选中一条馆藏复本记录。"); return; }
            auto c=tbl->item(r,0)->data(Qt::UserRole).toJsonArray();
            QString curPhys=c[5].toString();
            QString curLabel = curPhys=="repair"?"维修中":(curPhys=="lost"?"已遗失":"正常在架");
            Object payload{{"op","copyupdate"},{"token",token},{"id",c[0].toInt()}};
            QList<Field> flds{
                {"status","物理状态",curLabel,{"正常在架","维修中","已遗失"},{"available","repair","lost"}},
                {"location","馆藏地",c[4].toString()}
            };
            if(!form(&dlg,"修改馆藏复本 #"+QString::number(c[0].toInt()),flds,payload)) return;
            try {
                request(payload);
                snapshot=request({{"op","view"},{"token",token}});
                lastVersion=snapshot.value("version").toVariant().toLongLong();
                render();
                reloadRows();
                QMessageBox::information(&dlg,"更新成功",QString("复本 #%1 的状态与馆藏地已更新。").arg(c[0].toInt()));
            } catch(const Failure &e) {
                QMessageBox::warning(&dlg,"更新失败",e.message);
            }
        });

        dlg.exec();
    }

    void importBooksCsv() {
        auto path=QFileDialog::getOpenFileName(this,"选择图书 CSV 文件",{},"CSV 文件 (*.csv);;所有文件 (*.*)");
        if(path.isEmpty()) return;
        QString err;
        auto rows=csv::parseFile(path,&err);
        if(!err.isEmpty()) throw Failure{err};
        if(rows.isEmpty()) throw Failure{"CSV 文件为空"};
        int start=0;
        if(!rows.first().isEmpty() && rows.first()[0].toLower().contains("isbn")) start=1;
        if(start>=rows.size()) throw Failure{"CSV 中没有可导入的数据行"};

        QSet<QString> existingIsbns;
        for(const auto &bv:snapshot["books"].toArray()) existingIsbns.insert(bv.toArray()[1].toString().trimmed());

        QDialog dlg(this);
        dlg.setWindowTitle("批量导入图书 · 预览校验");
        dlg.resize(900,520);
        auto v=new QVBoxLayout(&dlg);
        auto tip=new QLabel("列顺序：ISBN, 书名, 作者, 分类, 出版社, 出版年份, 新增册数, 馆藏地（所有行将在同一事务内写入，任一行出错将整体回滚）");
        tip->setWordWrap(true);
        tip->setObjectName("caption");
        v->addWidget(tip);

        auto preview=new QTableWidget(0,8);
        preview->setHorizontalHeaderLabels({"ISBN","书名","作者","分类","出版社","年份","新增册数","校验状态"});
        preview->horizontalHeader()->setStretchLastSection(true);
        preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
        preview->verticalHeader()->hide();

        QJsonArray payloadRows;
        int addCount=0, updCount=0, errCount=0;
        for(int r=start;r<rows.size();++r) {
            const auto &cols=rows[r];
            auto at=[&](int idx){ return idx<cols.size()?cols[idx].trimmed():QString(); };
            QString isbn=at(0), title=at(1), author=at(2), cat=at(3), pub=at(4), yearStr=at(5), copyStr=at(6), loc=at(7);
            if(cat.isEmpty()) cat="未分类";
            if(loc.isEmpty()) loc="南校总馆";
            bool okYear=true, okCopy=true;
            int year=yearStr.isEmpty()?0:yearStr.toInt(&okYear);
            int copies=copyStr.isEmpty()?1:copyStr.toInt(&okCopy);
            QString rowErr;
            if(isbn.isEmpty() || isbn.size()>32) rowErr="ISBN 为空或过长";
            else if(title.isEmpty() || title.size()>160) rowErr="书名为空或过长";
            else if(author.isEmpty() || author.size()>120) rowErr="作者为空或过长";
            else if(!okYear || (year!=0 && (year<1800 || year>2100))) rowErr="出版年份不合法";
            else if(!okCopy || copies<0 || copies>100) rowErr="册数需为 0–100";

            int i=preview->rowCount();
            preview->insertRow(i);
            preview->setItem(i,0,new QTableWidgetItem(isbn));
            preview->setItem(i,1,new QTableWidgetItem(title));
            preview->setItem(i,2,new QTableWidgetItem(author));
            preview->setItem(i,3,new QTableWidgetItem(cat));
            preview->setItem(i,4,new QTableWidgetItem(pub));
            preview->setItem(i,5,new QTableWidgetItem(year?QString::number(year):"—"));
            preview->setItem(i,6,new QTableWidgetItem(QString::number(copies)));
            auto stItem=new QTableWidgetItem;
            if(!rowErr.isEmpty()) {
                ++errCount;
                stItem->setText("错误："+rowErr);
                stItem->setForeground(QColor("#b42318"));
                for(int c=0;c<7;++c) preview->item(i,c)->setBackground(QColor("#fff2f1"));
                stItem->setBackground(QColor("#fff2f1"));
            } else if(existingIsbns.contains(isbn)) {
                ++updCount;
                stItem->setText("更新");
                stItem->setForeground(QColor("#1d5fa7"));
                payloadRows.append(Object{{"isbn",isbn},{"title",title},{"author",author},{"category",cat},{"publisher",pub},{"pub_year",year},{"copies",copies},{"location",loc}});
            } else {
                ++addCount;
                stItem->setText("新增");
                stItem->setForeground(QColor("#116953"));
                payloadRows.append(Object{{"isbn",isbn},{"title",title},{"author",author},{"category",cat},{"publisher",pub},{"pub_year",year},{"copies",copies},{"location",loc}});
            }
            preview->setItem(i,7,stItem);
        }
        preview->resizeColumnsToContents();
        v->addWidget(preview,1);

        auto summary=new QLabel(QString("共 %1 行：新增 %2 条 · 更新 %3 条 · 错误 %4 条").arg(rows.size()-start).arg(addCount).arg(updCount).arg(errCount));
        summary->setStyleSheet(errCount>0?"color:#b42318;font-weight:bold;":"color:#116953;font-weight:bold;");
        v->addWidget(summary);

        QDialogButtonBox btns(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        auto okBtn=btns.button(QDialogButtonBox::Ok);
        okBtn->setText("确认事务导入");
        okBtn->setEnabled(errCount==0 && !payloadRows.isEmpty());
        btns.button(QDialogButtonBox::Cancel)->setText("取消");
        connect(&btns,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(&btns,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
        v->addWidget(&btns);
        if(dlg.exec()!=QDialog::Accepted) return;

        auto res=request({{"op","bookimport"},{"token",token},{"rows",payloadRows}});
        refresh();
        QMessageBox::information(this,"导入成功",
            QString("已在一个事务内完成导入：新增 %1 种、更新 %2 种、新增馆藏 %3 册。")
                .arg(res["inserted"].toInt()).arg(res["updated"].toInt()).arg(res["copiesAdded"].toInt()));
    }

    void exportBooksCsv() {
        auto path=QFileDialog::getSaveFileName(this,"导出图书清单","books_export.csv","CSV 文件 (*.csv)");
        if(path.isEmpty()) return;
        QList<QStringList> out;
        for(const auto &bv:snapshot["books"].toArray()) {
            auto b=bv.toArray();
            out.append({b[1].toString(),b[2].toString(),b[3].toString(),b[6].toString(),b[7].toString(),
                        b[8].toInt()?QString::number(b[8].toInt()):"",QString::number(b[4].toInt()),
                        QString::number(b[5].toInt()),b[9].toInt()?"正常":"已注销"});
        }
        QString err;
        if(!csv::writeFile(path,{"ISBN","书名","作者","分类","出版社","出版年","总册数","可借数","状态"},out,&err))
            throw Failure{err};
        statusBar()->showMessage(QString("已导出 %1 条图书记录到 %2").arg(out.size()).arg(path),8000);
        QMessageBox::information(this,"导出成功",QString("已导出 %1 条图书记录到：\n%2").arg(out.size()).arg(path));
    }

    void exportLoansCsv(bool overdueOnly) {
        auto path=QFileDialog::getSaveFileName(this,overdueOnly?"导出全部逾期名单":"导出全量借阅记录",
            overdueOnly?"overdue_export.csv":"loans_export.csv","CSV 文件 (*.csv)");
        if(path.isEmpty()) return;
        auto res=request({{"op","exportloans"},{"token",token},{"overdueOnly",overdueOnly}});
        QList<QStringList> out;
        for(const auto &lv:res["loans"].toArray()) {
            auto l=lv.toArray();
            QString status=l[8].toString();
            double fine=l[9].toDouble();
            bool paid=l.size()>11 && l[11].toInt()!=0;
            out.append({QString::number(l[0].toInt()),l[1].toString(),l[2].toString(),QString::number(l[3].toInt()),
                        l[4].toString(),l[5].toString(),l[6].isNull()?"":l[6].toString(),status,
                        QString::number(fine,'f',2),fine>0.001?(paid?"已结清":"未缴"):"无"});
        }
        QString err;
        if(!csv::writeFile(path,{"借阅号","读者","书名","馆藏号","借出日期","应还日期","归还日期","状态","滞纳金(元)","缴费状态"},out,&err))
            throw Failure{err};
        statusBar()->showMessage(QString("已导出 %1 条记录到 %2").arg(out.size()).arg(path),8000);
        QMessageBox::information(this,"导出成功",QString("已导出全量 %1 条记录到：\n%2").arg(out.size()).arg(path));
    }

    void changeOwnPassword() {
        Object payload{{"op","changepwd"},{"token",token}};
        QList<Field> fields{
            {"old_password","原密码",{}},
            {"new_password","新密码（1–128 字符）",{}},
            {"confirm_password","确认新密码",{}}
        };
        if(!form(this,"修改当前账号密码",fields,payload)) return;
        if(payload["new_password"].toString()!=payload["confirm_password"].toString())
            throw Failure{"两次输入的新密码不一致，请重新输入。"};
        payload.remove("confirm_password");
        request(payload);
        QMessageBox::information(this,"修改成功","账号密码已修改成功，下次登录请使用新密码。");
    }

    void act(QString op,QString key) {
        if(op=="importcsv") { importBooksCsv(); return; }
        if(op=="exportbooks") { exportBooksCsv(); return; }
        if(op=="exportloans") { exportLoansCsv(false); return; }
        if(op=="exportoverdue") { exportLoansCsv(true); return; }
        if(op=="lend") { lendDialog(0); return; }

        auto currentRow=[&]() -> QJsonArray {
            auto table=tables[key];
            if(!table || table->currentRow()<0) throw Failure{"请先选择一条记录"};
            QJsonArray row;
            for(int j=0;j<table->columnCount();++j) row.append(table->item(table->currentRow(),j)->text());
            return row;
        };

        if(op=="lendbook") {
            auto row=currentRow();
            lendDialog(row[0].toString().toInt());
            return;
        }
        if(op=="media") {
            auto row=currentRow();
            editMediaDialog(row[0].toString().toInt());
            return;
        }
        if(op=="viewcopies") {
            auto row=currentRow();
            viewCopiesDialog(row[0].toString().toInt());
            return;
        }
        if(op=="fulfillhold") {
            auto t=tables["holds"];
            if(!t || t->currentRow()<0) throw Failure{"请先选择一条预约记录"};
            auto h=t->item(t->currentRow(),0)->data(Qt::UserRole).toJsonArray();
            if(h[3].isNull()) throw Failure{"该预约仍在排队，尚未分配到书馆藏册，暂时无法代办领取。"};
            auto ans=QMessageBox::question(this,"确认代办领取",
                QString("确定为读者「%1」办理《%2》的预约到书领取（馆藏册 #%3）吗？")
                    .arg(h[1].toString(),h[2].toString()).arg(h[3].toInt()),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes);
            if(ans!=QMessageBox::Yes) return;
            auto res=request({{"op","borrow"},{"token",token},{"id",h[5].toInt()},{"readerId",h[7].toInt()}});
            refresh();
            QString due=res.value("due").toString();
            QMessageBox::information(this,"领取成功",
                QString("已为读者「%1」办结《%2》的到书借阅！%3")
                    .arg(h[1].toString(),h[2].toString(),due.isEmpty()?"":"\n应还日期："+due));
            return;
        }

        Object data{{"op",op},{"token",token}};
        QList<Field> fields;
        QString dialogTitle="填写信息";

        if(op=="book") {
            dialogTitle="登记新书目";
            fields={{"isbn","ISBN（相同则更新）",{}},{"title","书名",{}},{"author","作者",{}},
                    {"category","分类（如 计算机）","未分类"},{"publisher","出版社",{}},{"pub_year","出版年份（如 2023）",{}}};
        } else if(op=="editbook") {
            auto row=currentRow();
            auto b=findBookById(row[0].toString().toInt());
            if(b.isEmpty()) throw Failure{"未找到对应书目"};
            data["op"]="book";
            dialogTitle="编辑书目信息";
            fields={{"isbn","ISBN",b[1].toString()},
                    {"title","书名",b[2].toString()},
                    {"author","作者",b[3].toString()},
                    {"category","分类",b[6].toString().isEmpty()?"未分类":b[6].toString()},
                    {"publisher","出版社",b[7].toString()},
                    {"pub_year","出版年份",b[8].toInt()?QString::number(b[8].toInt()):""}};
        } else if(op=="user") {
            dialogTitle="新建读者账号";
            QStringList names,ids;
            for(const auto &v:snapshot["types"].toArray()) { auto t=v.toArray(); names<<t[1].toString(); ids<<QString::number(t[0].toInt()); }
            fields={{"name","读者账号",{}},{"password","初始密码",{}},{"confirm_password","确认密码",{}},{"type_id","读者类别",names.value(0),names,ids}};
        } else if(op=="resetuserpwd") {
            auto row=currentRow();
            if(row[2].toString()=="馆员") throw Failure{"不能在此重置馆员账号密码，请使用顶栏「修改密码」或 Reset-Login.cmd"};
            data["id"]=row[0].toString().toInt();
            dialogTitle="重置读者密码 · " + row[1].toString();
            fields={{"password","新密码",{}},{"confirm_password","确认新密码",{}}};
        } else if(op=="setusertype") {
            auto row=currentRow();
            if(row[2].toString()=="馆员") throw Failure{"馆员账号无需变更读者类别"};
            data["id"]=row[0].toString().toInt();
            dialogTitle="修改读者类别 · " + row[1].toString();
            QStringList names,ids;
            for(const auto &v:snapshot["types"].toArray()) { auto t=v.toArray(); names<<t[1].toString(); ids<<QString::number(t[0].toInt()); }
            fields={{"type_id","新读者类别",row[3].toString(),names,ids}};
        } else if(op=="types") {
            auto row=currentRow();
            data["id"]=row[0].toString().toInt();
            dialogTitle="修改读者类别规则 · " + row[1].toString();
            fields={{"max_books","借阅上限（册）",row[2].toString()},
                    {"loan_days","借期（天）",row[3].toString()},
                    {"renew_count","续借次数",row[4].toString()},
                    {"renew_days","续借延长（天）",row[5].toString()},
                    {"fine_per_day","滞纳金（元/天）",row[6].toString()},
                    {"hold_hours","预约保留（小时）",row.size()>7?row[7].toString():"48"}};
        } else {
            auto row=currentRow();
            data["id"]=row[0].toString().toInt();
            if(op=="copies") {
                dialogTitle="新增馆藏册 · " + row[2].toString();
                fields={{"count","新增册数（1–100）","1"},{"location","馆藏地","南校总馆"}};
            }
        }

        // Confirmation dialogs for state-changing / destructive actions
        if(op=="bookoff" || op=="bookon") {
            auto row=currentRow();
            auto answer=QMessageBox::question(this,op=="bookoff"?"确认注销书目":"确认恢复书目",
                op=="bookoff"?QString("确定注销书目《%1》吗？注销后将停止外借并显示为灰色。").arg(row[2].toString())
                             :QString("确定恢复书目《%1》并允许外借吗？").arg(row[2].toString()),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
            if(answer!=QMessageBox::Yes) return;
        } else if(op=="useroff" || op=="useron") {
            auto row=currentRow();
            auto answer=QMessageBox::question(this,op=="useroff"?"确认注销读者":"确认恢复读者",
                op=="useroff"?QString("确定注销读者账号「%1」吗？注销后该账号将无法登录。").arg(row[1].toString())
                             :QString("确定恢复读者账号「%1」吗？").arg(row[1].toString()),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
            if(answer!=QMessageBox::Yes) return;
        } else if(op=="return") {
            auto row=currentRow();
            auto answer=QMessageBox::question(this,"确认办理归还",
                QString("确定为读者「%1」办理《%2》（馆藏 #%3）归还吗？").arg(row[1].toString(),row[2].toString(),row[3].toString()),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes);
            if(answer!=QMessageBox::Yes) return;
        } else if(op=="payfine") {
            auto row=currentRow();
            auto answer=QMessageBox::question(this,"确认罚金结清",
                QString("确定将读者「%1」借阅《%2》的滞纳金（%3）标记为已结清吗？").arg(row[1].toString(),row[2].toString(),row[7].toString()),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes);
            if(answer!=QMessageBox::Yes) return;
        } else if(op=="cancel") {
            auto row=currentRow();
            auto answer=QMessageBox::question(this,"确认取消预约",
                QString("确定取消读者「%1」对《%2》的预约记录吗？").arg(row[1].toString(),row[2].toString()),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
            if(answer!=QMessageBox::Yes) return;
        }

        if(!fields.isEmpty() && !form(this,dialogTitle,fields,data)) return;
        if(op=="user" || op=="resetuserpwd") {
            if(data["password"].toString()!=data["confirm_password"].toString())
                throw Failure{"两次输入的密码不一致，请重新输入。"};
            data.remove("confirm_password");
        }
        auto res=request(data);
        refresh();

        QString title="操作成功", message="操作已完成。";
        if(op=="book") { title="登记成功"; message="新书目信息已保存。"; }
        else if(op=="editbook") { title="更新成功"; message="书目信息已更新保存。"; }
        else if(op=="user") { title="创建成功"; message=QString("读者账号「%1」已创建成功。").arg(data["name"].toString()); }
        else if(op=="resetuserpwd") { title="重置成功"; message="该读者登录密码已重置生效。"; }
        else if(op=="setusertype") { title="修改成功"; message="读者类别已变更，新借阅规则即时生效。"; }
        else if(op=="types") { title="规则已更新"; message="该读者类别的借阅上限、借期与滞纳金费率已更新。"; }
        else if(op=="copies") { title="入藏成功"; message=QString("已新增 %1 册馆藏并自动生成条码。").arg(data["count"].toString()); }
        else if(op=="bookoff") { title="已注销"; message="书目已注销并移至队列末尾。"; }
        else if(op=="bookon") { title="已恢复"; message="书目已恢复正常借阅状态。"; }
        else if(op=="useroff") { title="已注销"; message="读者账号已停用注销。"; }
        else if(op=="useron") { title="已恢复"; message="读者账号已恢复正常使用。"; }
        else if(op=="return") {
            title="归还成功";
            double fine=res.value("fine").toDouble();
            message=fine>0.001
                ? QString("图书已办理归还！本次产生逾期滞纳金 ¥%1，请及时办理罚金结清。").arg(fine,0,'f',2)
                : "图书已成功办理归还，馆藏库存已实时恢复（如有预约读者将自动分配）。";
        }
        else if(op=="payfine") { title="结清成功"; message="该笔逾期滞纳金已标记为结清。"; }
        else if(op=="cancel") { title="已取消预约"; message="该预约记录已取消，若有保留馆藏已自动释放。"; }

        statusBar()->showMessage(message,8000);
        QMessageBox::information(this,title,message);
    }

    QTableWidget *makeTable(QString key,QStringList columns,QStringList hidden) {
        auto table=new QTableWidget(0,columns.size());
        tables[key]=table;
        table->setHorizontalHeaderLabels(columns);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setAlternatingRowColors(true);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table->horizontalHeader()->setStretchLastSection(true);
        table->setShowGrid(false);
        table->verticalHeader()->hide();
        table->verticalHeader()->setDefaultSectionSize(44);
        for(auto h:hidden) table->hideColumn(h.toInt());
        return table;
    }

    QHBoxLayout *buildOpsRow(const QString &key, const QList<QPair<QString,QString>> &ops) {
        auto head=new QHBoxLayout;
        head->setSpacing(8);
        head->addStretch();
        for(auto op:ops) {
            auto button=new QPushButton(op.second);
            button->setCursor(Qt::PointingHandCursor);
            if(op.first.startsWith("sel:")) {
                auto realOp=op.first.mid(4);
                selections[key].append(button);
                connect(button,&QPushButton::clicked,this,[this,realOp,key]{
                    try { act(realOp,key); } catch(const Failure &e){ QMessageBox::warning(this,"操作提示",e.message); }
                });
            } else {
                connect(button,&QPushButton::clicked,this,[this,op,key]{
                    try { act(op.first,key); } catch(const Failure &e){ QMessageBox::warning(this,"操作提示",e.message); }
                });
            }
            head->addWidget(button);
        }
        return head;
    }

    QWidget *pageShell(const QString &title, QVBoxLayout *&outInnerLayout) {
        auto page=new QWidget;
        page->setObjectName("transparentPage");
        auto outer=new QVBoxLayout(page);
        outer->setContentsMargins(0,0,0,0);
        outer->setSpacing(0);

        auto ph=new campus::CampusFullHero(":/campus/img08.jpg",108,false,0.5,0.68);
        auto phLay=new QVBoxLayout(ph);
        phLay->setContentsMargins(48,18,48,16);
        phLay->setSpacing(4);
        auto crumb=new QLabel("馆员工作台  /  "+title);
        crumb->setStyleSheet("color:rgba(220,235,228,215); font-size:8.5pt;");
        phLay->addWidget(crumb);
        auto phTitle=new QLabel(title);
        phTitle->setStyleSheet("font:bold 20pt 'SimSun','宋体'; color:#ffffff; letter-spacing:2px;");
        phLay->addWidget(phTitle);
        outer->addWidget(ph);

        auto inner=new QWidget;
        inner->setObjectName("transparentPage");
        outInnerLayout=new QVBoxLayout(inner);
        outInnerLayout->setContentsMargins(40,18,40,16);
        outInnerLayout->setSpacing(12);
        outer->addWidget(inner,1);
        return page;
    }

    QWidget *booksPage() {
        QVBoxLayout *layout=nullptr;
        auto page=pageShell("图书管理",layout);

        // Search & filter bar
        auto filterRow=new QHBoxLayout;
        filterRow->setSpacing(10);
        booksSearch=new QLineEdit;
        booksSearch->setPlaceholderText("搜索 ISBN、书名、作者、分类或出版社…");
        booksSearch->setClearButtonEnabled(true);
        filterRow->addWidget(booksSearch,2);

        booksCat=new QComboBox;
        booksCat->addItem("全部分类");
        booksCat->setMinimumWidth(120);
        filterRow->addWidget(booksCat);

        booksState=new QComboBox;
        booksState->addItems({"全部状态","仅看正常","仅看可借","仅看已注销"});
        booksState->setMinimumWidth(116);
        filterRow->addWidget(booksState);

        auto resetBtn=new QPushButton("重置筛选");
        resetBtn->setObjectName("secondary");
        resetBtn->setCursor(Qt::PointingHandCursor);
        filterRow->addWidget(resetBtn);

        booksCountLabel=new QLabel;
        booksCountLabel->setStyleSheet("color:#526f66; font-size:9pt; padding-left:6px;");
        filterRow->addWidget(booksCountLabel);
        layout->addLayout(filterRow);

        connect(booksSearch,&QLineEdit::textChanged,this,[this]{ renderBooksTable(); });
        connect(booksCat,&QComboBox::currentIndexChanged,this,[this]{ renderBooksTable(); });
        connect(booksState,&QComboBox::currentIndexChanged,this,[this]{ renderBooksTable(); });
        connect(resetBtn,&QPushButton::clicked,this,[this]{
            booksSearch->clear();
            booksCat->setCurrentIndex(0);
            booksState->setCurrentIndex(0);
        });

        layout->addLayout(buildOpsRow("books",{
            {"book","登记书目"},{"sel:editbook","编辑书目"},{"sel:lendbook","为读者借出"},
            {"sel:copies","新增馆藏册"},{"sel:viewcopies","复本明细"},{"sel:media","封面与简介"},
            {"importcsv","导入 CSV"},{"exportbooks","导出 CSV"},
            {"sel:bookoff","注销书目"},{"sel:bookon","恢复书目"}
        }));

        auto table=makeTable("books",{"ID","ISBN","书名","作者","分类","出版社","年份","在架/总册","状态"},{"0"});
        layout->addWidget(table,1);
        connect(table,&QTableWidget::itemSelectionChanged,this,[this]{ updateSelectionButtons("books"); });
        connect(table,&QTableWidget::cellDoubleClicked,this,[this](int,int){
            try { act("viewcopies","books"); } catch(const Failure &e){ QMessageBox::warning(this,"操作提示",e.message); }
        });
        updateSelectionButtons("books");
        return page;
    }

    QWidget *circulationPage() {
        QVBoxLayout *layout=nullptr;
        auto page=pageShell("借还与预约管理",layout);

        auto tabs=new QTabWidget;
        tabs->setStyleSheet(
            "QTabWidget::pane { border:0; background:transparent; }"
            "QTabBar::tab { background:#e6f0eb; color:#2b4f45; padding:8px 22px; margin-right:6px; border-top-left-radius:8px; border-top-right-radius:8px; font-weight:bold; }"
            "QTabBar::tab:selected { background:#116953; color:#ffffff; }"
        );

        // Tab 1: Loans
        auto loanTab=new QWidget;
        loanTab->setObjectName("transparentPage");
        auto lLay=new QVBoxLayout(loanTab);
        lLay->setContentsMargins(0,12,0,0);
        lLay->setSpacing(10);

        auto lFilter=new QHBoxLayout;
        lFilter->setSpacing(10);
        loansSearch=new QLineEdit;
        loansSearch->setPlaceholderText("搜索借阅号、读者、书名或馆藏号…");
        loansSearch->setClearButtonEnabled(true);
        lFilter->addWidget(loansSearch,2);
        loansState=new QComboBox;
        loansState->addItems({"全部状态","当前在借","已逾期","未缴罚金","已归还"});
        loansState->setMinimumWidth(116);
        lFilter->addWidget(loansState);
        auto lReset=new QPushButton("重置");
        lReset->setObjectName("secondary");
        lFilter->addWidget(lReset);
        loansCountLabel=new QLabel;
        loansCountLabel->setStyleSheet("color:#526f66; font-size:9pt;");
        lFilter->addWidget(loansCountLabel);
        lLay->addLayout(lFilter);

        connect(loansSearch,&QLineEdit::textChanged,this,[this]{ renderLoansTable(); });
        connect(loansState,&QComboBox::currentIndexChanged,this,[this]{ renderLoansTable(); });
        connect(lReset,&QPushButton::clicked,this,[this]{ loansSearch->clear(); loansState->setCurrentIndex(0); });

        lLay->addLayout(buildOpsRow("loans",{
            {"lend","办理借出"},{"sel:return","办理归还"},{"sel:payfine","罚金结清"},
            {"exportloans","导出全量借阅 CSV"},{"exportoverdue","导出全部逾期名单"}
        }));

        auto loanTable=makeTable("loans",{"借阅号","读者","书名","馆藏号","借出日期","应还日期","状态","滞纳金"},{"0","3"});
        lLay->addWidget(loanTable,1);
        connect(loanTable,&QTableWidget::itemSelectionChanged,this,[this]{ updateSelectionButtons("loans"); });
        updateSelectionButtons("loans");
        tabs->addTab(loanTab,"借阅与归还办理");

        // Tab 2: Holds
        auto holdTab=new QWidget;
        holdTab->setObjectName("transparentPage");
        auto hLay=new QVBoxLayout(holdTab);
        hLay->setContentsMargins(0,12,0,0);
        hLay->setSpacing(10);

        auto hFilter=new QHBoxLayout;
        hFilter->setSpacing(10);
        holdsSearch=new QLineEdit;
        holdsSearch->setPlaceholderText("搜索预约号、读者或书名…");
        holdsSearch->setClearButtonEnabled(true);
        hFilter->addWidget(holdsSearch,2);
        holdsCountLabel=new QLabel;
        holdsCountLabel->setStyleSheet("color:#526f66; font-size:9pt;");
        hFilter->addWidget(holdsCountLabel);
        hFilter->addStretch();
        hLay->addLayout(hFilter);
        connect(holdsSearch,&QLineEdit::textChanged,this,[this]{ renderHoldsTable(); });

        hLay->addLayout(buildOpsRow("holds",{
            {"sel:fulfillhold","代办到书领取"},{"sel:cancel","取消预约"}
        }));

        auto holdTable=makeTable("holds",{"预约号","读者","书名","分配馆藏","保留截止","排队时间","状态"},{"0"});
        hLay->addWidget(holdTable,1);
        connect(holdTable,&QTableWidget::itemSelectionChanged,this,[this]{ updateSelectionButtons("holds"); });
        updateSelectionButtons("holds");
        tabs->addTab(holdTab,"预约排队管理");

        layout->addWidget(tabs,1);
        return page;
    }

    QWidget *usersPage() {
        QVBoxLayout *layout=nullptr;
        auto page=pageShell("读者管理",layout);

        auto filterRow=new QHBoxLayout;
        filterRow->setSpacing(10);
        usersSearch=new QLineEdit;
        usersSearch->setPlaceholderText("搜索登录名、角色或读者类别…");
        usersSearch->setClearButtonEnabled(true);
        filterRow->addWidget(usersSearch,2);
        usersState=new QComboBox;
        usersState->addItems({"全部账号","仅看正常","仅看已注销"});
        usersState->setMinimumWidth(116);
        filterRow->addWidget(usersState);
        filterRow->addStretch();
        layout->addLayout(filterRow);

        connect(usersSearch,&QLineEdit::textChanged,this,[this]{ renderUsersTable(); });
        connect(usersState,&QComboBox::currentIndexChanged,this,[this]{ renderUsersTable(); });

        layout->addLayout(buildOpsRow("users",{
            {"user","新建读者"},{"sel:resetuserpwd","重置密码"},{"sel:setusertype","修改类别"},
            {"sel:useroff","注销读者"},{"sel:useron","恢复读者"}
        }));

        auto table=makeTable("users",{"编号","登录名","角色","读者类别","当前在借","账号状态"},{"0"});
        layout->addWidget(table,1);
        connect(table,&QTableWidget::itemSelectionChanged,this,[this]{ updateSelectionButtons("users"); });
        updateSelectionButtons("users");
        return page;
    }

    QWidget *typesPage() {
        QVBoxLayout *layout=nullptr;
        auto page=pageShell("读者类别与借阅规则",layout);
        layout->addLayout(buildOpsRow("types",{{"sel:types","修改类别规则"}}));
        auto table=makeTable("types",{"编号","读者类别","借阅上限","借期（天）","续借次数","续借天数","滞纳金(元/天)","保留时长(h)"},{"0"});
        layout->addWidget(table,1);
        connect(table,&QTableWidget::itemSelectionChanged,this,[this]{ updateSelectionButtons("types"); });
        updateSelectionButtons("types");
        return page;
    }

    QWidget *statsPage() {
        QVBoxLayout *layout=nullptr;
        auto page=pageShell("借阅分析与综合热度",layout);

        auto scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto sheet=new QWidget;
        sheet->setObjectName("transparentPage");
        auto dash=new QVBoxLayout(sheet);
        dash->setContentsMargins(0,0,12,16);
        dash->setSpacing(16);

        auto charts=new QHBoxLayout;
        charts->setSpacing(16);
        auto p1=chartPanel("近六个月借阅趋势",months); p1->setMinimumHeight(230);
        auto p2=chartPanel("累计借阅分类占比",categories); p2->setMinimumHeight(230);
        charts->addWidget(p1,1);
        charts->addWidget(p2,1);
        dash->addLayout(charts);

        auto row2=new QHBoxLayout;
        row2->setSpacing(16);

        auto heatPanel=new QFrame;
        heatPanel->setObjectName("kpi");
        heatPanel->setMinimumHeight(388);
        auto hbox=new QVBoxLayout(heatPanel);
        hbox->setContentsMargins(22,18,22,16);
        hbox->setSpacing(6);
        auto htitle=new QLabel("星期 × 时段借阅热力图");
        htitle->setObjectName("heading");
        hbox->addWidget(htitle);
        heatInsight->setTextFormat(Qt::RichText);
        heatInsight->setStyleSheet("color:#48695f;font-size:9pt;padding-bottom:4px;");
        hbox->addWidget(heatInsight);
        hbox->addWidget(heatmap,1);
        row2->addWidget(heatPanel,5);

        auto circPanel=new QFrame;
        circPanel->setObjectName("kpi");
        circPanel->setMinimumHeight(388);
        auto cbox=new QVBoxLayout(circPanel);
        cbox->setContentsMargins(22,18,22,18);
        cbox->setSpacing(10);
        auto ctitle=new QLabel("馆藏流通率与冷门下架建议");
        ctitle->setObjectName("heading");
        cbox->addWidget(ctitle);
        circSummary->setTextFormat(Qt::RichText);
        circSummary->setWordWrap(true);
        circSummary->setStyleSheet("color:#244e43;font-size:9.5pt;line-height:1.5;");
        cbox->addWidget(circSummary);
        idleList->setStyleSheet("QListWidget{background:#fafcfa;border:1px solid #e1ebe6;border-radius:10px;padding:6px;} QListWidget::item{padding:6px 8px;color:#3d5c52;border-bottom:1px solid #eef4f1;}");
        cbox->addWidget(idleList,1);
        row2->addWidget(circPanel,4);
        dash->addLayout(row2);

        // Search hotspots & missing acquisition suggestions
        auto row3=new QHBoxLayout;
        row3->setSpacing(16);
        auto mkSearchCard=[](const QString &t, QListWidget *lw){
            auto card=new QFrame;
            card->setObjectName("kpi");
            card->setMinimumHeight(210);
            auto b=new QVBoxLayout(card);
            b->setContentsMargins(22,16,22,16);
            b->setSpacing(8);
            auto h=new QLabel(t);
            h->setObjectName("heading");
            b->addWidget(h);
            lw->setStyleSheet("QListWidget{background:#fafcfa;border:1px solid #e1ebe6;border-radius:10px;padding:6px;} QListWidget::item{padding:5px 8px;color:#3d5c52;border-bottom:1px solid #eef4f1;}");
            b->addWidget(lw,1);
            return card;
        };
        row3->addWidget(mkSearchCard("读者高频热搜词",topSearchList),1);
        row3->addWidget(mkSearchCard("零结果缺书热词（采编参考）",missingSearchList),1);
        dash->addLayout(row3);

        auto rankHead=new QHBoxLayout;
        auto rankTitle=new QLabel("书目综合热度完整排行（综合热度 = 借阅 × 3 + 收藏 × 2 + 搜索/查看 × 1）");
        rankTitle->setObjectName("heading");
        rankHead->addWidget(rankTitle);
        rankHead->addStretch();
        statsSearch=new QLineEdit;
        statsSearch->setPlaceholderText("筛选书名或 ISBN…");
        statsSearch->setClearButtonEnabled(true);
        statsSearch->setMaximumWidth(280);
        rankHead->addWidget(statsSearch);
        dash->addLayout(rankHead);
        connect(statsSearch,&QLineEdit::textChanged,this,[this]{ renderStatsTable(); });

        auto table=makeTable("stats",{"书名","ISBN","借阅次数","收藏次数","搜索/查看","综合热度"},{});
        table->setMinimumHeight(360);
        dash->addWidget(table);
        scroll->setWidget(sheet);
        layout->addWidget(scroll,1);
        return page;
    }

    QWidget *auditPage() {
        QVBoxLayout *layout=nullptr;
        auto page=pageShell("操作审计日志",layout);
        auto fRow=new QHBoxLayout;
        auditSearch=new QLineEdit;
        auditSearch->setPlaceholderText("按操作人、操作类型、目标对象或操作详情搜索…");
        auditSearch->setClearButtonEnabled(true);
        fRow->addWidget(auditSearch,1);
        layout->addLayout(fRow);
        connect(auditSearch,&QLineEdit::textChanged,this,[this]{ renderAuditTable(); });

        auto table=makeTable("audit",{"时间","操作人","操作类型","目标对象","操作详情"},{});
        layout->addWidget(table,1);
        return page;
    }

    QWidget *overviewPage() {
        auto sheet=new QWidget;
        sheet->setObjectName("transparentPage");
        auto outer=new QVBoxLayout(sheet);
        outer->setContentsMargins(0,0,0,0);
        outer->setSpacing(0);

        auto hero=new campus::CampusFullHero(":/campus/img08.jpg",290,true,0.5,0.56);
        auto heroLay=new QVBoxLayout(hero);
        heroLay->setContentsMargins(32,28,32,26);
        heroLay->setSpacing(8);
        heroLay->setAlignment(Qt::AlignCenter);

        heroLay->addWidget(new campus::CampusWordmark(true,52),0,Qt::AlignHCenter);

        auto heroTitle=new QLabel("馆务运行概览");
        heroTitle->setAlignment(Qt::AlignCenter);
        heroTitle->setStyleSheet("font:bold 23pt 'SimSun','宋体'; color:#ffffff; letter-spacing:4px;");
        heroLay->addWidget(heroTitle);

        auto heroSub=new QLabel("博学 · 审问 · 慎思 · 明辨 · 笃行");
        heroSub->setAlignment(Qt::AlignCenter);
        heroSub->setStyleSheet("color:#f6e2b4; font-size:10pt; letter-spacing:3.2px; padding-bottom:8px;");
        heroLay->addWidget(heroSub);

        auto quick=new QHBoxLayout;
        quick->setSpacing(12);
        quick->setAlignment(Qt::AlignCenter);
        auto loanBtn=new QPushButton("借还与预约办理");
        loanBtn->setCursor(Qt::PointingHandCursor);
        loanBtn->setStyleSheet("QPushButton { background:#f6e2b4; color:#163f35; border:0; border-radius:18px; padding:8px 22px; font-weight:bold; }"
                               "QPushButton:hover { background:#ffecc5; }");
        connect(loanBtn,&QPushButton::clicked,this,[this]{ goPage(2); });
        auto bookBtn=new QPushButton("图书管理");
        bookBtn->setCursor(Qt::PointingHandCursor);
        bookBtn->setStyleSheet("QPushButton { background:rgba(255,255,255,34); color:#ffffff; border:1px solid rgba(255,255,255,120); border-radius:18px; padding:8px 20px; }"
                               "QPushButton:hover { background:rgba(255,255,255,60); }");
        connect(bookBtn,&QPushButton::clicked,this,[this]{ goPage(1); });
        auto statBtn=new QPushButton("热度排行与热力图");
        statBtn->setCursor(Qt::PointingHandCursor);
        statBtn->setStyleSheet("QPushButton { background:rgba(255,255,255,34); color:#ffffff; border:1px solid rgba(255,255,255,120); border-radius:18px; padding:8px 20px; }"
                               "QPushButton:hover { background:rgba(255,255,255,60); }");
        connect(statBtn,&QPushButton::clicked,this,[this]{ goPage(5); });
        quick->addWidget(loanBtn);
        quick->addWidget(bookBtn);
        quick->addWidget(statBtn);
        heroLay->addLayout(quick);
        outer->addWidget(hero);

        auto subbar=new QFrame;
        subbar->setFixedHeight(44);
        subbar->setStyleSheet("background:#ffffff; border:0; border-bottom:1px solid #dce6e1;");
        auto subLay=new QHBoxLayout(subbar);
        subLay->setContentsMargins(48,0,48,0);
        auto subLeft=new QLabel("中大图书馆 · 馆员工作台（支持自动实时同步）");
        subLeft->setStyleSheet("background:transparent; color:#526d65; font-size:9pt;");
        auto subRight=new QLabel("馆藏编目 · 借还预约 · 综合热度分析 · 审计追踪");
        subRight->setStyleSheet("background:transparent; color:#526d65; font-size:9pt; letter-spacing:1px;");
        subLay->addWidget(subLeft);
        subLay->addStretch();
        subLay->addWidget(subRight);
        outer->addWidget(subbar);

        auto wrap=new QWidget;
        wrap->setObjectName("transparentPage");
        auto wh=new QHBoxLayout(wrap);
        wh->setContentsMargins(40,26,40,34);
        auto body=new QWidget;
        body->setObjectName("transparentPage");
        body->setMaximumWidth(1280);
        body->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
        auto layout=new QVBoxLayout(body);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(18);
        wh->addStretch(1);
        wh->addWidget(body,100);
        wh->addStretch(1);
        outer->addWidget(wrap,1);

        auto grid=new QGridLayout;
        grid->setSpacing(16);
        const QList<QPair<QString,QPair<QString,QString>>> cards={
            {"books",{"书目总数","种"}},
            {"copies",{"馆藏册数","册"}},
            {"loans",{"在借册数","册"}},
            {"overdue",{"逾期未还","册"}},
            {"readers",{"注册读者","人"}}
        };
        int col=0;
        for(const auto &c:cards) {
            auto card=new QFrame;
            card->setObjectName("kpi");
            auto box=new QVBoxLayout(card);
            box->setContentsMargins(22,20,22,18);
            box->setSpacing(4);
            auto value=new QLabel("0");
            value->setObjectName("kpiValue");
            kpiValues[c.first]=value;
            box->addWidget(value);
            auto label=new QLabel(QString("%1 · %2").arg(c.second.first,c.second.second));
            label->setObjectName("kpiLabel");
            box->addWidget(label);
            grid->addWidget(card,0,col++);
        }
        layout->addLayout(grid);

        auto panel=new QFrame;
        panel->setObjectName("kpi");
        auto chart=new QVBoxLayout(panel);
        chart->setContentsMargins(26,20,26,24);
        auto header=new QHBoxLayout;
        auto title=new QLabel("综合热度榜 · 前五名（借阅×3 + 收藏×2 + 搜索/查看×1）");
        title->setObjectName("heading");
        header->addWidget(title);
        header->addStretch();
        auto more=new QPushButton("完整排行与热力图  →");
        more->setCursor(Qt::PointingHandCursor);
        connect(more,&QPushButton::clicked,this,[this]{ goPage(5); });
        header->addWidget(more);
        chart->addLayout(header);
        popular->setColumnStretch(1,1);
        popular->setHorizontalSpacing(20);
        popular->setVerticalSpacing(19);
        chart->addSpacing(12);
        chart->addLayout(popular);
        layout->addWidget(panel);
        layout->addStretch();
        outer->addWidget(new campus::CampusFooter);

        auto scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(sheet);
        return scroll;
    }

public:
    bool wantsSwitch() const { return switchRequested; }
    Admin(Object login,QString name):token(login["token"].toString()) {
        setWindowTitle("中大图书馆 · 管理端");
        auto screen=QGuiApplication::primaryScreen();
        auto area=screen?screen->availableGeometry():QRect(0,0,1560,960);
        resize(qMin(1560,int(area.width()*0.94)),qMin(960,int(area.height()*0.92)));
        setMinimumSize(qMin(1160,area.width()),qMin(680,area.height()));

        auto central=new QWidget;
        setCentralWidget(central);
        auto layout=new QVBoxLayout(central);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(0);

        auto appbar=new QFrame;
        appbar->setObjectName("appbar");
        appbar->setFixedHeight(72);
        appbar->setStyleSheet("QFrame#appbar { background:#103e36; border-bottom:1px solid rgba(226,191,121,64); }");
        auto bar=new QHBoxLayout(appbar);
        bar->setContentsMargins(32,0,32,0);
        bar->setSpacing(10);
        bar->addWidget(new campus::CampusWordmark(true,34));
        auto barSep=new QFrame;
        barSep->setFixedSize(1,22);
        barSep->setStyleSheet("background:rgba(255,255,255,70); border:0;");
        bar->addWidget(barSep);
        auto masthead=new QLabel("馆务端");
        masthead->setObjectName("masthead");
        masthead->setStyleSheet("font:bold 14pt 'SimSun','宋体'; color:#ffffff; letter-spacing:2px;");
        bar->addWidget(masthead);
        bar->addStretch();

        auto navBox=new QHBoxLayout;
        navBox->setSpacing(14);
        bar->addLayout(navBox);

        bar->addSpacing(6);
        auto rightSep=new QFrame;
        rightSep->setFixedSize(1,20);
        rightSep->setStyleSheet("background:rgba(255,255,255,46); border:0;");
        bar->addWidget(rightSep);
        bar->addSpacing(4);

        navConnBadge->setFixedHeight(26);
        navConnBadge->setAlignment(Qt::AlignCenter);
        navConnBadge->setStyleSheet("background:rgba(216,238,228,46); color:#b7eed6; border:1px solid rgba(183,238,214,82); border-radius:13px; padding:0 12px; font-size:8.5pt;");
        bar->addWidget(navConnBadge,0,Qt::AlignVCenter);

        auto avatar=new QLabel(name.isEmpty()?"管":name.left(1).toUpper());
        avatar->setFixedSize(30,30);
        avatar->setAlignment(Qt::AlignCenter);
        avatar->setStyleSheet("background:#1d8067; color:#ffffff; border:1px solid rgba(246,226,180,115); border-radius:15px; font-weight:bold; font-size:9.5pt;");
        bar->addWidget(avatar);

        auto who=new QLabel(name);
        who->setStyleSheet("color:rgba(240,248,244,235); font-size:9.5pt;");
        bar->addWidget(who);

        auto refreshButton=new QPushButton("刷新");
        refreshButton->setObjectName("ghost");
        refreshButton->setCursor(Qt::PointingHandCursor);
        refreshButton->setStyleSheet("QPushButton#ghost { background:transparent; color:#dcece5; border:1px solid rgba(255,255,255,60); border-radius:6px; padding:5px 10px; font-size:9pt; }"
                                     "QPushButton#ghost:hover { background:rgba(255,255,255,28); color:#ffffff; }");
        bar->addWidget(refreshButton);
        connect(refreshButton,&QPushButton::clicked,this,[this]{ refresh(false); });

        auto pwdBtn=new QPushButton("改密");
        pwdBtn->setObjectName("ghost");
        pwdBtn->setCursor(Qt::PointingHandCursor);
        pwdBtn->setStyleSheet("QPushButton#ghost { background:transparent; color:#dcece5; border:1px solid rgba(255,255,255,60); border-radius:6px; padding:5px 10px; font-size:9pt; }"
                              "QPushButton#ghost:hover { background:rgba(255,255,255,28); color:#ffffff; }");
        bar->addWidget(pwdBtn);
        connect(pwdBtn,&QPushButton::clicked,this,[this]{
            try { changeOwnPassword(); } catch(const Failure &e){ QMessageBox::warning(this,"操作提示",e.message); }
        });

        auto switchBtn=new QPushButton("切换账号");
        switchBtn->setObjectName("ghost");
        switchBtn->setCursor(Qt::PointingHandCursor);
        switchBtn->setStyleSheet("QPushButton#ghost { background:transparent; color:#f6e2b4; border:1px solid rgba(246,226,180,95); border-radius:6px; padding:5px 10px; font-size:9pt; }"
                                 "QPushButton#ghost:hover { background:rgba(246,226,180,32); color:#ffffff; }");
        bar->addWidget(switchBtn);
        connect(switchBtn,&QPushButton::clicked,this,[this]{ switchRequested=true; close(); });

        layout->addWidget(appbar);
        connBanner->setRetryHandler([this]{ refresh(false); });
        layout->addWidget(connBanner);
        statusBar()->addPermanentWidget(statusLight);

        auto content=new campus::CampusContentPanel;
        auto contentLayout=new QVBoxLayout(content);
        contentLayout->setContentsMargins(0,0,0,0);
        contentLayout->setSpacing(0);
        contentLayout->addWidget(stack);
        layout->addWidget(content,1);

        stack->addWidget(overviewPage());
        stack->addWidget(booksPage());
        stack->addWidget(circulationPage());
        stack->addWidget(usersPage());
        stack->addWidget(typesPage());
        stack->addWidget(statsPage());
        stack->addWidget(auditPage());

        QStringList pages{"概览","图书管理","借还管理","读者管理","读者类别","数据分析","审计日志"};
        for(int i=0;i<pages.size();++i) {
            auto nb=new QPushButton(pages[i]);
            nb->setCursor(Qt::PointingHandCursor);
            navBox->addWidget(nb);
            navButtons.append(nb);
            connect(nb,&QPushButton::clicked,this,[this,i]{ goPage(i); });
        }
        goPage(0);

        // Lightweight version-based auto-refresh every 2.5s
        pollTimer->setInterval(2500);
        connect(pollTimer,&QTimer::timeout,this,[this]{ pollVersion(); });
        pollTimer->start();

        refresh(false);
    }
};

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    app.setStyleSheet(libraryTheme + R"(

        QProgressBar {background:#e6f0eb;border:none;border-radius:6px;}
        QProgressBar::chunk {background:#23846b;border-radius:6px;}
        QFrame#kpi {background:#ffffff;border:1px solid #d9e5df;border-radius:14px;}
        QLabel#kpiValue {font:bold 24pt 'SimSun','宋体';color:#116953;}
        QLabel#kpiLabel {color:#526f66;font-size:9pt;}

        QPushButton {background:#116953;color:white;border:0;border-radius:8px;padding:7px 14px;}
        QPushButton:hover {background:#23866c;}
        QPushButton:disabled {background:#e2ddd3;color:#a9a49a;}
        QPushButton#secondary {background:#ffffff;color:#116953;border:1px solid #c6dbd2;border-radius:8px;padding:7px 14px;}
        QPushButton#secondary:hover {background:#eaf4ef;border-color:#116953;}

        QLineEdit {background:white;border:1px solid #d9e5df;border-radius:8px;padding:7px 12px;color:#333333;}
        QLineEdit:focus {border:1px solid #116953;}
        QPlainTextEdit {background:white;border:1px solid #d9e5df;border-radius:8px;padding:8px;color:#333333;}
        QComboBox {background:white;border:1px solid #d9e5df;border-radius:8px;padding:6px 12px;color:#333333;}
        QComboBox QAbstractItemView {background:white;border:1px solid #d9e5df;selection-background-color:#f6e7e4;selection-color:#333333;}

        QWidget#transparentPage {background:transparent;}
        QScrollArea {background:transparent;border:0;}
        QScrollArea > QWidget > QWidget {background:transparent;}
        QDialog {background:#f4f7f5;}
        QMessageBox {background:#f4f7f5;}
    )");
    QString lastUser;
    QString serverAddr = loadSavedEndpoint();
    for(;;) {
        QString password;
        if(!campus::showLoginDialog(
                nullptr,
                "中大图书馆 · 管理端登录",
                ":/campus/img08.jpg",0.5,0.52,
                "SUN YAT-SEN UNIVERSITY · ADMIN",
                "馆员工作台",
                "博学 · 审问 · 慎思 · 明辨 · 笃行",
                "馆员登录",
                "中山大学图书馆 · 馆务管理系统",
                "馆员账号",
                "请输入馆员账号",
                lastUser,password,&serverAddr)) return 0;
        QString addrErr;
        if(!applyLibraryEndpoint(serverAddr,&addrErr)) {
            QMessageBox::warning(nullptr,"服务器地址无效",addrErr);
            continue;
        }
        serverAddr = libraryEndpointText();
        Object login{{"op","login"},{"name",lastUser},{"password",password}};
        try {
            auto session=request(login);
            if(!session["admin"].toBool()) {
                QMessageBox::information(nullptr,"权限不足","读者账号请使用 LibraryClient 登录。");
                continue;
            }
            Admin window(session,login["name"].toString());
            window.show();
            int code=app.exec();
            if(!window.wantsSwitch()) return code;
        } catch(const Failure &e){ QMessageBox::warning(nullptr,"登录提示",e.message); }
    }
}
