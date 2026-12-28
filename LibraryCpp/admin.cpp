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
    Object snapshot;
    QStackedWidget *stack=new QStackedWidget;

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
    QMap<QString,QTableWidget*> tables;
    QMap<QString,QLabel*> kpiValues;
    QMap<QString,QList<QPushButton*>> selections;

    QGridLayout *months=new QGridLayout;
    QGridLayout *categories=new QGridLayout;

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

    QGridLayout *popular=new QGridLayout;

    void showPopularBooks(const QJsonArray &stats) {
        while(auto item=popular->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        int maximum=stats.isEmpty()?0:stats.first().toArray()[2].toInt();
        if(maximum==0) {
            popular->addWidget(new QLabel("暂无借阅记录"),0,0,1,3);
            return;
        }
        for(int i=0;i<qMin(5,int(stats.size()));++i) {
            auto book=stats[i].toArray();
            int count=book[2].toInt();
            if(count==0) break;
            auto title=new QLabel;
            title->setTextFormat(Qt::PlainText);
            title->setText(QString("%1    %2").arg(i+1).arg(title->fontMetrics().elidedText(book[0].toString(),Qt::ElideRight,220)));
            title->setToolTip(book[0].toString()+" · "+book[1].toString());
            auto bar=new QProgressBar;
            bar->setRange(0,maximum);
            bar->setValue(count);
            bar->setTextVisible(false);
            bar->setFixedHeight(12);
            popular->addWidget(title,i,0);
            popular->addWidget(bar,i,1);
            popular->addWidget(new QLabel(QString("%1 次").arg(count)),i,2,Qt::AlignRight);
        }
    }

    void refresh() {
        asyncApi->send({{"op","view"},{"token",token}},
            [this](const Object &next) {
                snapshot=next;
                render();
                statusLight->setConnected(true, QString("已连 %1").arg(libraryEndpointText()));
                navConnBadge->setText(libraryIsRemote() ? ("● 远程 " + libraryHost()) : "● 已连服务端");
                navConnBadge->setToolTip("当前服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(216,238,228,46); color:#b7eed6; border:1px solid rgba(183,238,214,82); border-radius:13px; padding:0 12px; font-size:8.5pt;");
                connBanner->markConnected();
                statusBar()->showMessage("已更新", 3000);
            },
            [this](const QString &err) {
                statusLight->setConnected(false, QString("已断开 %1").arg(libraryEndpointText()));
                navConnBadge->setText("● 连接断开");
                navConnBadge->setToolTip("无法连接服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(236,156,148,54); color:#ffd2ce; border:1px solid rgba(255,180,174,100); border-radius:13px; padding:0 12px; font-size:8.5pt;");
                connBanner->markDisconnected(err);
                statusBar()->showMessage("连接断开：" + err, 5000);
            });
    }

    void render() {
        auto books=snapshot["books"].toArray();
        auto loans=snapshot["loans"].toArray();
        auto holds=snapshot["holds"].toArray();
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

        auto fill=[&](QTableWidget *table,const QJsonArray &rows,QVector<int> map,std::function<void(int,const QJsonArray&)> decorate){
            if(!table) return;
            QSignalBlocker block(table);
            table->setCurrentCell(-1,-1);
            table->setRowCount(0);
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
            }
        };

        for(const auto &buttons:selections) for(auto button:buttons) button->setEnabled(false);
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
        showPopularBooks(snapshot["stats"].toArray());
        fill(tables.value("stats"),snapshot["stats"].toArray(),{0,1,2},{});
        fill(tables.value("audit"),snapshot["audit"].toArray(),{0,1,2,3,4},{});
        if(tables.contains("books")) {
            fill(tables["books"],books,{0,2,3,6,7,8,-1},[this](int i,const QJsonArray &row){
                auto t=tables["books"];
                if(row[9].toInt()==0) for(int c=0;c<t->columnCount();++c) t->item(i,c)->setForeground(QColor("#9aa39e"));
                if(row[6].toString().isEmpty()) t->item(i,3)->setText("未分类");
                if(row[7].toString().isEmpty()) t->item(i,4)->setText("—");
                if(row[8].toInt()==0) t->item(i,5)->setText("—");
                else t->item(i,5)->setText(QString::number(row[8].toInt()));
                t->item(i,6)->setText(QString("%1 / %2").arg(row[5].toInt()).arg(row[4].toInt()));
                t->item(i,6)->setTextAlignment(Qt::AlignCenter);
            });
        }
        if(tables.contains("loans")) {
            fill(tables["loans"],loans,{0,1,2,3,4,5,8,-1},[this](int i,const QJsonArray &row){
                auto t=tables["loans"];
                QString status=row[8].toString();
                double fine=row[9].toDouble();
                bool paid=row.size()>11 && row[11].toInt()!=0;
                if(status=="已逾期") t->item(i,6)->setForeground(QColor("#b84131"));
                else if(status=="即将到期") t->item(i,6)->setForeground(QColor("#9a621a"));
                if(fine>0.001) {
                    t->item(i,7)->setText(paid?QString("¥%1（已结清）").arg(fine,0,'f',2):QString("¥%1（未缴）").arg(fine,0,'f',2));
                    t->item(i,7)->setForeground(paid?QColor("#178a5b"):QColor("#b84131"));
                } else {
                    t->item(i,7)->setText("—");
                }
            });
        }
        if(tables.contains("users")) {
            fill(tables["users"],users,{0,1,2,5},[this](int i,const QJsonArray &row){
                Q_UNUSED(row)
                Q_UNUSED(i)
            });
        }
        if(tables.contains("types")) {
            fill(tables["types"],types,{0,1,2,3,4,5,7},[this](int i,const QJsonArray &row){
                Q_UNUSED(row)
                auto t=tables["types"];
                for(int c=2;c<=6;++c) t->item(i,c)->setTextAlignment(Qt::AlignCenter);
            });
        }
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
    }

    void exportLoansCsv(bool overdueOnly) {
        auto path=QFileDialog::getSaveFileName(this,overdueOnly?"导出逾期名单":"导出借阅记录",
            overdueOnly?"overdue_export.csv":"loans_export.csv","CSV 文件 (*.csv)");
        if(path.isEmpty()) return;
        QList<QStringList> out;
        for(const auto &lv:snapshot["loans"].toArray()) {
            auto l=lv.toArray();
            QString status=l[8].toString();
            if(overdueOnly && status!="已逾期") continue;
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
    }

    void act(QString op,QString key) {
        if(op=="importcsv") { importBooksCsv(); return; }
        if(op=="exportbooks") { exportBooksCsv(); return; }
        if(op=="exportloans") { exportLoansCsv(false); return; }
        if(op=="exportoverdue") { exportLoansCsv(true); return; }
        Object data{{"op",op},{"token",token}};
        QList<Field> fields;
        auto currentRow=[&]() -> QJsonArray {
            auto table=tables[key];
            if(!table || table->currentRow()<0) throw Failure{"请先选择一条记录"};
            QJsonArray row;
            for(int j=0;j<table->columnCount();++j) row.append(table->item(table->currentRow(),j)->text());
            return row;
        };
        if(op=="book") {
            fields={{"isbn","ISBN（相同则更新）",{}},{"title","书名",{}},{"author","作者",{}},
                    {"category","分类（如 计算机）","未分类"},{"publisher","出版社",{}},{"pub_year","出版年份（如 2023）",{}}};
        } else if(op=="user") {
            QStringList names,ids;
            for(const auto &v:snapshot["types"].toArray()) { auto t=v.toArray(); names<<t[1].toString(); ids<<QString::number(t[0].toInt()); }
            fields={{"name","读者账号",{}},{"password","初始密码",{}},{"confirm_password","确认密码",{}},{"type_id","读者类别",names.value(0),names,ids}};
        } else if(op=="types") {
            auto row=currentRow();
            data["id"]=row[0].toString().toInt();
            fields={{"max_books","借阅上限（册）",row[2].toString()},
                    {"loan_days","借期（天）",row[3].toString()},
                    {"renew_count","续借次数",row[4].toString()},
                    {"renew_days","续借延长（天）",row[5].toString()},
                    {"hold_hours","预约保留（小时）",row.size()>6?row[6].toString():"48"}};
        } else {
            auto row=currentRow();
            data["id"]=row[0].toString().toInt();
            if(op=="copies") fields={{"count","新增册数（1–100）","1"},{"location","馆藏地","南校总馆"}};
        }
        if(op=="bookoff" || op=="bookon") {
            auto answer=QMessageBox::question(this,op=="bookoff"?"确认注销书目":"确认恢复书目",
                op=="bookoff"?"注销后书目会移到队列末尾并显示为灰色，确定继续吗？":"确定恢复这条书目吗？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
            if(answer!=QMessageBox::Yes) return;
        }
        if(!fields.isEmpty() && !form(this,"填写信息",fields,data)) return;
        if(op=="user") {
            if(data["password"].toString()!=data["confirm_password"].toString())
                throw Failure{"两次输入的密码不一致，请重新输入。"};
            data.remove("confirm_password");
        }
        request(data);
        refresh();
        QString message="操作成功";
        if(op=="book") message="书目已保存";
        else if(op=="user") message="读者已创建";
        else if(op=="types") message="读者类别已更新";
        else if(op=="copies") message="已增加馆藏册";
        else if(op=="bookoff") message="书目已注销";
        else if(op=="bookon") message="书目已恢复";
        else if(op=="useroff") message="读者已注销";
        else if(op=="useron") message="读者已恢复";
        else if(op=="return") message="已归还";
        else if(op=="payfine") message="滞纳金已结清";
        statusBar()->showMessage(message,8000);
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
        table->verticalHeader()->setDefaultSectionSize(46);
        for(auto h:hidden) table->hideColumn(h.toInt());
        return table;
    }

    QWidget *tablePage(QString key,QString title,QStringList columns,QStringList hidden,QList<QPair<QString,QString>> ops) {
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
        auto layout=new QVBoxLayout(inner);
        layout->setContentsMargins(44,20,44,18);
        layout->setSpacing(14);
        outer->addWidget(inner,1);

        if(!ops.isEmpty()) {
            auto head=new QHBoxLayout;
            head->setSpacing(10);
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
            layout->addLayout(head);
        }

        if(key=="stats") {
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

            auto rankTitle=new QLabel("累计借阅完整排行");
            rankTitle->setObjectName("heading");
            dash->addWidget(rankTitle);
            auto table=makeTable(key,columns,hidden);
            table->setMinimumHeight(360);
            dash->addWidget(table);
            scroll->setWidget(sheet);
            layout->addWidget(scroll,1);
            return page;
        }
        auto table=makeTable(key,columns,hidden);
        layout->addWidget(table,1);
        connect(table,&QTableWidget::itemSelectionChanged,this,[this,key,table]{
            bool empty=table->currentRow()<0;
            for(auto b:selections[key]) b->setEnabled(!empty);
        });
        for(auto b:selections[key]) b->setEnabled(false);
        return page;
    }

    QWidget *overviewPage() {
        auto sheet=new QWidget;
        sheet->setObjectName("transparentPage");
        auto outer=new QVBoxLayout(sheet);
        outer->setContentsMargins(0,0,0,0);
        outer->setSpacing(0);

        // Edge-to-edge centered Hero matching LibraryClient & Web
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
        auto loanBtn=new QPushButton("借还办理");
        loanBtn->setCursor(Qt::PointingHandCursor);
        loanBtn->setStyleSheet("QPushButton { background:#f6e2b4; color:#163f35; border:0; border-radius:18px; padding:8px 22px; font-weight:bold; }"
                               "QPushButton:hover { background:#ffecc5; }");
        connect(loanBtn,&QPushButton::clicked,this,[this]{ goPage(2); });
        auto bookBtn=new QPushButton("图书管理");
        bookBtn->setCursor(Qt::PointingHandCursor);
        bookBtn->setStyleSheet("QPushButton { background:rgba(255,255,255,34); color:#ffffff; border:1px solid rgba(255,255,255,120); border-radius:18px; padding:8px 20px; }"
                               "QPushButton:hover { background:rgba(255,255,255,60); }");
        connect(bookBtn,&QPushButton::clicked,this,[this]{ goPage(1); });
        auto statBtn=new QPushButton("借阅热力图与分析");
        statBtn->setCursor(Qt::PointingHandCursor);
        statBtn->setStyleSheet("QPushButton { background:rgba(255,255,255,34); color:#ffffff; border:1px solid rgba(255,255,255,120); border-radius:18px; padding:8px 20px; }"
                               "QPushButton:hover { background:rgba(255,255,255,60); }");
        connect(statBtn,&QPushButton::clicked,this,[this]{ goPage(5); });
        quick->addWidget(loanBtn);
        quick->addWidget(bookBtn);
        quick->addWidget(statBtn);
        heroLay->addLayout(quick);
        outer->addWidget(hero);

        // Crisp white subbar
        auto subbar=new QFrame;
        subbar->setFixedHeight(44);
        subbar->setStyleSheet("background:#ffffff; border:0; border-bottom:1px solid #dce6e1;");
        auto subLay=new QHBoxLayout(subbar);
        subLay->setContentsMargins(48,0,48,0);
        auto subLeft=new QLabel("中大图书馆 · 馆员工作台");
        subLeft->setStyleSheet("background:transparent; color:#526d65; font-size:9pt;");
        auto subRight=new QLabel("馆藏编目 · 流通管理 · 借阅分析 · 审计追踪");
        subRight->setStyleSheet("background:transparent; color:#526d65; font-size:9pt; letter-spacing:1px;");
        subLay->addWidget(subLeft);
        subLay->addStretch();
        subLay->addWidget(subRight);
        outer->addWidget(subbar);

        // Centered main container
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
        auto title=new QLabel("热门借阅 · 前五名");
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

        // Top navbar matching LibraryClient & Web 1:1
        auto appbar=new QFrame;
        appbar->setObjectName("appbar");
        appbar->setFixedHeight(72);
        appbar->setStyleSheet("QFrame#appbar { background:#103e36; border-bottom:1px solid rgba(226,191,121,64); }");
        auto bar=new QHBoxLayout(appbar);
        bar->setContentsMargins(36,0,36,0);
        bar->setSpacing(12);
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
        navBox->setSpacing(16);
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
        refreshButton->setStyleSheet("QPushButton#ghost { background:transparent; color:#dcece5; border:1px solid rgba(255,255,255,60); border-radius:6px; padding:5px 12px; font-size:9pt; }"
                                     "QPushButton#ghost:hover { background:rgba(255,255,255,28); color:#ffffff; }");
        bar->addWidget(refreshButton);
        connect(refreshButton,&QPushButton::clicked,this,[this]{ refresh(); });

        auto switchBtn=new QPushButton("切换账号");
        switchBtn->setObjectName("ghost");
        switchBtn->setCursor(Qt::PointingHandCursor);
        switchBtn->setStyleSheet("QPushButton#ghost { background:transparent; color:#f6e2b4; border:1px solid rgba(246,226,180,95); border-radius:6px; padding:5px 12px; font-size:9pt; }"
                                 "QPushButton#ghost:hover { background:rgba(246,226,180,32); color:#ffffff; }");
        bar->addWidget(switchBtn);
        connect(switchBtn,&QPushButton::clicked,this,[this]{ switchRequested=true; close(); });

        layout->addWidget(appbar);
        connBanner->setRetryHandler([this]{ refresh(); });
        layout->addWidget(connBanner);
        statusBar()->addPermanentWidget(statusLight);

        auto content=new campus::CampusContentPanel;
        auto contentLayout=new QVBoxLayout(content);
        contentLayout->setContentsMargins(0,0,0,0);
        contentLayout->setSpacing(0);
        contentLayout->addWidget(stack);
        layout->addWidget(content,1);

        stack->addWidget(overviewPage());

        QStringList bookCols{"ID","书名","作者","分类","出版社","年份","在架/总册"};
        stack->addWidget(tablePage("books","图书管理",bookCols,{"0"},
            {{"book","登记 / 更新书目"},{"importcsv","导入 CSV"},{"exportbooks","导出 CSV"},{"sel:copies","新增馆藏册"},{"sel:bookoff","注销书目"},{"sel:bookon","恢复书目"}}));

        QStringList loanCols{"借阅号","读者","书名","馆藏号","借出日期","应还日期","状态","滞纳金"};
        stack->addWidget(tablePage("loans","借还管理",loanCols,{"0","3"},
            {{"sel:return","办理归还"},{"sel:payfine","罚金结清"},{"exportloans","导出借阅 CSV"},{"exportoverdue","导出逾期名单"}}));

        QStringList userCols{"编号","登录名","角色","读者类别"};
        stack->addWidget(tablePage("users","读者管理",userCols,{"0","2"},
            {{"user","新建读者"},{"sel:useroff","注销读者"},{"sel:useron","恢复读者"}}));

        QStringList typeCols{"编号","读者类别","借阅上限","借期（天）","续借次数","续借天数","保留时长(h)"};
        stack->addWidget(tablePage("types","读者类别",typeCols,{"0"},
            {{"sel:types","修改类别"}}));

        stack->addWidget(tablePage("stats","借阅分析与累计排行",
            {"书名","ISBN","累计借阅次数"},{},{}));
        stack->addWidget(tablePage("audit","操作审计日志",
            {"时间","操作人","操作类型","目标对象","操作详情"},{},{}));

        QStringList pages{"概览","图书管理","借还管理","读者管理","读者类别","数据分析","审计日志"};
        for(int i=0;i<pages.size();++i) {
            auto nb=new QPushButton(pages[i]);
            nb->setCursor(Qt::PointingHandCursor);
            navBox->addWidget(nb);
            navButtons.append(nb);
            connect(nb,&QPushButton::clicked,this,[this,i]{ goPage(i); });
        }
        goPage(0);

        refresh();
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

        QPushButton {background:#116953;color:white;border:0;border-radius:8px;padding:8px 20px;}
        QPushButton:hover {background:#23866c;}
        QPushButton:disabled {background:#e2ddd3;color:#a9a49a;}

        QLineEdit {background:white;border:1px solid #d9e5df;border-radius:8px;padding:9px 12px;color:#333333;}
        QLineEdit:focus {border:1px solid #116953;}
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
