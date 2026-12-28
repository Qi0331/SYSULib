#include "theme.h"
#include "campus_ui.h"
#include "common/library_api.h"

class BookCard : public QFrame {
public:
    BookCard(const QJsonArray &row,const QPixmap &cover,bool favorite=false,QWidget *parent=nullptr):QFrame(parent) {
        setObjectName("bookCard");
        setProperty("disabledBook",row[9].toInt()==0);
        setProperty("selected",false);
        auto line=new QHBoxLayout(this);
        line->setContentsMargins(14,12,16,12);
        line->setSpacing(16);

        auto art=new QLabel;
        art->setObjectName("cardCover");
        art->setFixedSize(66,88);
        if(!cover.isNull())
            art->setPixmap(cover.scaled(art->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
        line->addWidget(art);

        auto body=new QVBoxLayout;
        body->setSpacing(3);
        body->setContentsMargins(0,0,0,0);

        auto title=new QLabel(row[2].toString());
        title->setObjectName("cardTitle");
        title->setTextFormat(Qt::PlainText);
        title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        body->addWidget(title);

        QStringList meta{row[3].toString()};
        if(!row[7].toString().isEmpty()) meta<<row[7].toString();
        if(row[8].toInt()>0) meta<<QString::number(row[8].toInt());
        auto sub=new QLabel(meta.join("  ·  "));
        sub->setObjectName("cardMeta");
        sub->setTextFormat(Qt::PlainText);
        sub->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        body->addWidget(sub);

        auto tags=new QHBoxLayout;
        tags->setContentsMargins(0,4,0,0);
        tags->setSpacing(8);
        int available=row[5].toInt(), total=row[4].toInt();
        auto state=new QLabel(available>0?QString("在架 %1 / %2").arg(available).arg(total):QString("全部借出"));
        state->setObjectName(available>0?"cardTagGreen":"cardTagGray");
        tags->addWidget(state);
        if(!row[6].toString().isEmpty()) {
            auto tag=new QLabel(row[6].toString());
            tag->setObjectName("cardTag");
            tags->addWidget(tag);
        }
        if(row[9].toInt()==0) {
            auto off=new QLabel("已注销");
            off->setObjectName("cardTagRed");
            tags->addWidget(off);
        }
        tags->addStretch();
        body->addLayout(tags);
        body->addStretch();
        line->addLayout(body,1);
        auto star=new QPushButton(favorite?"★":"☆");
        star->setObjectName("favoriteButton"); star->setToolTip("加入或移出书单"); star->setFixedSize(34,30);
        line->addWidget(star,0,Qt::AlignTop);
    }
};

class Library : public QMainWindow {
    QString token;
    bool switchRequested=false;
    AsyncClient *asyncApi=new AsyncClient(this);
    StatusLight *statusLight=new StatusLight;
    QLabel *navConnBadge=new QLabel("● 已连服务端");
    QList<QPushButton*> navButtons;
    ReconnectBanner *connBanner=new ReconnectBanner;
    QTabWidget *tabs=new QTabWidget;
    QLineEdit *search=new QLineEdit;
    QComboBox *categoryFilter=new QComboBox;
    QComboBox *sortOrder=new QComboBox;
    QCheckBox *availableOnly=new QCheckBox("仅看可借");
    QSet<int> favorites;
    qint64 lastVersion=0;
    bool pollInFlight=false;
    bool refreshInFlight=false;
    QTimer *pollTimer=new QTimer(this);
    QTimer *searchTrackTimer=new QTimer(this);
    int lastTrackedBookId=-1;
    QString lastTrackedKeyword;

    void trackBookView(int bookId) {
        if(bookId<=0 || bookId==lastTrackedBookId) return;
        lastTrackedBookId=bookId;
        asyncApi->send({{"op","track"},{"token",token},{"bookId",bookId}},{},{});
    }

    void trackCurrentSearch() {
        QString kw=search->text().trimmed();
        if(kw.isEmpty() || kw.toLower()==lastTrackedKeyword) return;
        lastTrackedKeyword=kw.toLower();
        QJsonArray matched;
        int total=bookList?bookList->count():0;
        for(int i=0;i<qMin(5,total);++i) {
            auto row=bookList->item(i)->data(Qt::UserRole).toJsonArray();
            if(!row.isEmpty()) matched.append(row[0].toInt());
        }
        asyncApi->send({{"op","track"},{"token",token},{"keyword",kw},{"resultCount",total},{"matchedIds",matched}},{},{});
    }

    void syncFavoritesFromSnapshot() {
        favorites.clear();
        for(const auto &v:snapshot["favorites"].toArray()) favorites.insert(v.toInt());
    }
    void toggleFavorite(int id) {
        try {
            auto reply=request({{"op","favorite"},{"token",token},{"id",id}});
            favorites.clear();
            for(const auto &v:reply["favorites"].toArray()) favorites.insert(v.toInt());
            if(reply.contains("version")) lastVersion=reply["version"].toVariant().toLongLong();
            renderBookCards();
            buildHome();
            bool added=favorites.contains(id);
            QString msg=added?"已将该书加入「我的书单」（已同步至数据库）。":"已将该书从「我的书单」移出。";
            statusBar()->showMessage(msg,5000);
            QMessageBox::information(this,added?"收藏成功":"已取消收藏",msg);
        } catch(const Failure &e) {
            QMessageBox::warning(this,"书单操作失败",e.message);
        }
    }

    void changeOwnPassword() {
        Object payload{{"op","changepwd"},{"token",token}};
        QList<Field> fields{
            {"old_password","原密码",{}},
            {"new_password","新密码（1–128 字符）",{}},
            {"confirm_password","确认新密码",{}}
        };
        if(!form(this,"修改我的登录密码",fields,payload)) return;
        if(payload["new_password"].toString()!=payload["confirm_password"].toString())
            throw Failure{"两次输入的新密码不一致，请重新输入。"};
        payload.remove("confirm_password");
        request(payload);
        QMessageBox::information(this,"修改成功","密码已修改成功，下次登录请使用新密码。");
    }

    static QString categoryOf(const QJsonArray &row) {
        QString name=row[6].toString().trimmed();
        return name.isEmpty()?QStringLiteral("未分类"):name;
    }

    void updateCategories() {
        QSignalBlocker block(categoryFilter);
        const QString selected=categoryFilter->currentData().toString();
        QSet<QString> names;
        for(const auto &book:snapshot["books"].toArray()) names.insert(categoryOf(book.toArray()));
        auto categories=names.values();
        std::sort(categories.begin(),categories.end(),[](const QString &a,const QString &b){
            return QString::localeAwareCompare(a,b)<0;
        });
        categoryFilter->clear();
        categoryFilter->addItem("全部分类",QString());
        for(const auto &name:categories) categoryFilter->addItem(name,name);
        categoryFilter->setCurrentIndex(qMax(0,categoryFilter->findData(selected)));
    }

    void resetFilters(const QString &keyword={}) {
        QSignalBlocker categoryBlock(categoryFilter),stockBlock(availableOnly),searchBlock(search);
        categoryFilter->setCurrentIndex(0);
        availableOnly->setChecked(false);
        search->setText(keyword);
        renderBookCards();
    }
    QMap<QString,QTableWidget*> tables;
    QListWidget *bookList=nullptr;
    Object snapshot;
    QMap<QString,QLabel*> detailTitles, detailBodies, counts;
    QMap<QString,QList<QPushButton*>> selectionActions;

    QLabel *cover=new QLabel;
    QLabel *myName=nullptr,*myType=nullptr,*myQuota=nullptr,*myRule=nullptr;
    QString mediaPath(int id) const {
        return QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath("CampusLibrary/catalog/"+QString::number(id)+".json");
    }
    Object media(int id) const {
        Object res;
        QFile f(mediaPath(id));
        if(f.open(QIODevice::ReadOnly)) res=QJsonDocument::fromJson(f.readAll()).object();
        auto dbMap=snapshot["media"].toObject();
        QString key=QString::number(id);
        if(dbMap.contains(key)) {
            auto dbm=dbMap[key].toObject();
            if(!dbm["intro"].toString().isEmpty()) res["intro"]=dbm["intro"];
            if(dbm.contains("classic")) res["classic"]=dbm["classic"];
        }
        return res;
    }
    QScrollArea *home=nullptr;

    QPixmap jacket(const QJsonArray &row) {
        static const Object sources=[] {
            QFile file(":/jackets/sources.json");
            if(!file.open(QIODevice::ReadOnly)) return Object{};
            return QJsonDocument::fromJson(file.readAll()).object();
        }();
        const QString code=row[1].toString();
        QString title=row[2].toString(), author=row[3].toString();
        QPixmap image;
        if(image.loadFromData(QByteArray::fromBase64(media(row[0].toInt())["image"].toString().toLatin1())))
            return image;
        if(sources.contains(code) && sources[code].toObject()["title"].toString()==title
           && image.load(":/jackets/"+code+".jpg")) return image;
        QString category=row.size()>6?row[6].toString():QString();
        QColor base;
        if(category=="计算机") base=QColor("#2b4767");
        else if(category=="文学") base=QColor("#96352a");
        else if(category=="历史") base=QColor("#35513f");
        else if(category=="社科") base=QColor("#b08a51");
        else if(category=="经济") base=QColor("#52416a");
        else if(category=="艺术") base=QColor("#96633f");
        else base=QColor::fromHsl(int(qHash(title)%360),110,38);

        QPixmap pix(216,288);
        pix.fill(base);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);

        p.setPen(QPen(QColor(255,255,255,46),1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(206,278),86,86);

        p.setPen(QPen(QColor(255,255,255,70),1));
        p.drawLine(20,62,196,62);

        if(!category.isEmpty()) {
            p.setPen(QColor(255,255,255,165));
            p.setFont(QFont("Microsoft YaHei UI",8));
            p.drawText(QRect(20,22,176,22),Qt::AlignLeft|Qt::AlignVCenter,category);
        }

        p.setPen(QColor(255,255,255,242));
        p.setFont(QFont("SimSun",17,QFont::Bold));
        p.drawText(QRect(20,80,176,146),Qt::AlignLeft|Qt::AlignTop|Qt::TextWrapAnywhere,title);

        p.setPen(QColor(255,255,255,175));
        p.setFont(QFont("Microsoft YaHei UI",9));
        p.drawText(QRect(20,236,176,40),Qt::AlignLeft|Qt::AlignTop|Qt::TextWrapAnywhere,author);

        return pix;
    }

    void displayCover(const QJsonArray &row,QLabel *target=nullptr) {
        if(!target)target=cover;
        auto pix=jacket(row);
        target->setPixmap(pix.scaled(target->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
    }

    void editMedia(const QJsonArray &row) {
        int id=row[0].toInt();
        auto entry=media(id);
        QDialog dialog(this);
        dialog.setWindowTitle("编辑封面与简介");
        dialog.resize(460,480);
        QVBoxLayout layout(&dialog);
        auto title=new QLabel(row[2].toString());title->setTextFormat(Qt::PlainText);title->setObjectName("heading");layout.addWidget(title);
        QLabel preview;preview.setFixedSize(96,128);displayCover(row,&preview);layout.addWidget(&preview);
        QPushButton pick("选择本机图片…");layout.addWidget(&pick);
        connect(&pick,&QPushButton::clicked,&dialog,[&]{
            auto path=QFileDialog::getOpenFileName(&dialog,"选择封面",{},"图片 (*.png *.jpg *.jpeg *.bmp)");
            if(path.isEmpty())return;
            QImageReader reader(path);reader.setAutoTransform(true);
            auto img=reader.read();
            if(img.isNull()){QMessageBox::warning(&dialog,"图片读取失败",reader.errorString());return;}
            img=img.scaled(450,640,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
            if(!img.save(&buffer,"JPEG",85)){QMessageBox::warning(&dialog,"封面","图片转换失败");return;}
            entry["image"]=QString::fromLatin1(bytes.toBase64());
            preview.setPixmap(QPixmap::fromImage(img).scaled(preview.size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
        });
        layout.addWidget(new QLabel("内容简介"));
        QPlainTextEdit intro;intro.setPlainText(entry["intro"].toString());layout.addWidget(&intro);
        QCheckBox classic("加入经典选读");classic.setChecked(entry["classic"].toBool());layout.addWidget(&classic);
        QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);layout.addWidget(&buttons);
        connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted)return;
        entry["intro"]=intro.toPlainText().trimmed();entry["classic"]=classic.isChecked();
        auto path=mediaPath(id);QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);auto bytes=QJsonDocument(entry).toJson(QJsonDocument::Compact);
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())throw Failure{"保存失败，请检查资料目录权限。"};
        try {
            request({{"op","media"},{"token",token},{"id",id},{"intro",entry["intro"]},{"classic",entry["classic"]},{"image",entry["image"]}});
        } catch(const Failure &) { /* fallback to local cache if reader role */ }
        refresh();
    }

    void showDetail(const QString &key) {
        QJsonArray row;
        if(key=="books" && bookList) {
            auto item=bookList->currentItem();
            if(item) row=item->data(Qt::UserRole).toJsonArray();
        } else if(tables.contains(key)) {
            auto table=tables[key];
            auto item=table->item(table->currentRow(),0);
            if(item) row=item->data(Qt::UserRole).toJsonArray();
        }
        for(auto button:selectionActions[key]) button->setEnabled(!row.isEmpty());
        if(key=="books"){
            cover->setVisible(!row.isEmpty());
            if(row.isEmpty())cover->setProperty("coverIsbn",QVariant{}); else displayCover(row);
        }
        if(row.isEmpty()) {
            if(key=="books") cover->clear();
            detailTitles[key]->setText(key=="books"?"没有匹配的图书":"暂无记录");
            detailBodies[key]->clear();
            return;
        }
        int titleColumn=key=="users"?1:key=="stats"?0:2;
        detailTitles[key]->setText(row[titleColumn].toVariant().toString());
        static const int bookReverse[10]={0,1,2,3,7,8,4,5,6,-1};
        static const QStringList bookHeaders{"书目号","ISBN","书名","作者","分类","出版社","年份","总册数","可借"};
        QStringList lines;
        for(int i=0;i<row.size();++i) {
            if(i==titleColumn) continue;
            auto value=row[i].isNull()?QString("—"):row[i].toVariant().toString();
            int col=i;
            if(key=="books" && i<10) {
                col=bookReverse[i];
                if(col<0) continue;
                if(i==6 && value.isEmpty()) value="未分类";
                else if(i==7 && value.isEmpty()) value="—";
                else if(i==8 && row[8].toInt()==0) value="—";
            }
            QString headerText;
            if(key=="books" && col>=0 && col<bookHeaders.size()) headerText=bookHeaders[col];
            else if(tables.contains(key)) {
                auto header=tables[key]->horizontalHeaderItem(col);
                headerText=header?header->text():QString();
            }
            lines << QString("<tr><td style='color:#8a8378;padding:3px 10px 3px 0'>%1</td><td style='padding:3px 0'>%2</td></tr>")
                .arg(headerText.toHtmlEscaped(),value.toHtmlEscaped());
        }
        detailBodies[key]->setText((key=="books"?media(row[0].toInt())["intro"].toString().toHtmlEscaped().replace("\n","<br>"):QString())+"<table cellspacing='7'>"+lines.join("")+"</table>");
    }

    void renderBookCards() {
        if(!bookList) return;
        const auto current=bookList->currentItem();
        int previousId=current?current->data(Qt::UserRole).toJsonArray().at(0).toInt():-1;
        int prevScroll=bookList->verticalScrollBar()?bookList->verticalScrollBar()->value():0;
        int selected=0;
        const QString category=categoryFilter->currentData().toString();
        QSignalBlocker block(bookList);
        bookList->clear();
        const QString needle=search->text().trimmed();
        QList<QJsonArray> rows;
        for(auto value:snapshot["books"].toArray()) rows.append(value.toArray());
        QHash<int,int> popularity;
        for(auto value:snapshot["hotBooks"].toArray()) { auto r=value.toArray(); popularity[r[0].toInt()]=r[1].toInt(); }
        QHash<QString,int> preference;
        for(auto value:snapshot["loans"].toArray()) { auto l=value.toArray(); for(auto b:snapshot["books"].toArray()) if(b.toArray()[0].toInt()==l[10].toInt()) preference[b.toArray()[6].toString()]++; }
        std::stable_sort(rows.begin(),rows.end(),[&](const QJsonArray&a,const QJsonArray&b){
            if(favorites.contains(a[0].toInt())!=favorites.contains(b[0].toInt())) return favorites.contains(a[0].toInt());
            const int mode=sortOrder->currentData().toInt();
            if(mode==1 && popularity[a[0].toInt()]!=popularity[b[0].toInt()]) return popularity[a[0].toInt()]>popularity[b[0].toInt()];
            if(mode==2) return QString::localeAwareCompare(a[2].toString(),b[2].toString())<0;
            if(mode==3) return QString::localeAwareCompare(a[3].toString(),b[3].toString())<0;
            if(mode==4 && preference[a[6].toString()]!=preference[b[6].toString()]) return preference[a[6].toString()]>preference[b[6].toString()];
            return a[0].toInt()<b[0].toInt();
        });
        for(const auto &row:rows) {
            if(!category.isEmpty() && categoryOf(row)!=category) continue;
            if(availableOnly->isChecked() && (row[5].toInt()<=0 || !row[9].toInt())) continue;
            QStringList words;
            for(int j=1;j<=3;++j) words<<row[j].toString();
            if(!words.join(" ").contains(needle,Qt::CaseInsensitive)) continue;
            auto item=new QListWidgetItem;
            item->setData(Qt::UserRole,row);
            item->setSizeHint(QSize(0,112));
            if(row[0].toInt()==previousId) selected=bookList->count();
            bookList->addItem(item);
            auto card=new BookCard(row,jacket(row),favorites.contains(row[0].toInt()));
            auto star=card->findChild<QPushButton*>("favoriteButton");
            connect(star,&QPushButton::clicked,this,[this,row]{ toggleFavorite(row[0].toInt()); });
            bookList->setItemWidget(item,card);
        }
        if(bookList->count()) bookList->setCurrentRow(selected);
        if(bookList->verticalScrollBar()) bookList->verticalScrollBar()->setValue(prevScroll);
        if(counts.contains("books")) counts["books"]->setText(QString("%1 条记录").arg(bookList->count()));
        updateCardSelection();
        showDetail("books");
    }

    void updateCardSelection() {
        if(!bookList) return;
        int current=bookList->currentRow();
        for(int i=0;i<bookList->count();++i) {
            auto widget=bookList->itemWidget(bookList->item(i));
            if(!widget) continue;
            bool on=(i==current);
            if(widget->property("selected").toBool()==on) continue;
            widget->setProperty("selected",on);
            widget->style()->unpolish(widget);
            widget->style()->polish(widget);
        }
    }

    void render() {
        renderBookCards();
        for(auto it=tables.begin();it!=tables.end();++it) {
            if(it.key().startsWith("my") || it.key()=="books") continue;
            auto table=it.value();
            auto current=table->item(table->currentRow(),0);
            QString previous=current?current->text():QString{};
            int selected=0;
            QSignalBlocker block(table);
            table->setRowCount(0);
            for(auto value:snapshot[it.key()].toArray()) {
                auto row=value.toArray();
                if(it.key()=="books") {
                    QStringList words;
                    for(int j=1;j<=3;++j) words<<row[j].toString();
                    if(!words.join(" ").contains(search->text().trimmed(),Qt::CaseInsensitive)) continue;
                }
                int index=table->rowCount();
                table->insertRow(index);
                static const int bookMap[9]={0,1,2,3,6,7,8,4,5};
                int columns=table->columnCount();
                for(int j=0;j<columns;++j) {
                    int src=j;
                    if(it.key()=="books" && j<9) src=bookMap[j];
                    QString text=(src<row.size() && !row[src].isNull())?row[src].toVariant().toString():"—";
                    table->setItem(index,j,new QTableWidgetItem(text));
                }
                table->item(index,0)->setData(Qt::UserRole,row);
                if(it.key()=="books") {
                    table->item(index,2)->setIcon(QIcon(jacket(row).scaled(30,40,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
                    if(row[6].toString().isEmpty()) table->item(index,4)->setText("未分类");
                    if(row[7].toString().isEmpty()) table->item(index,5)->setText("—");
                    if(row[8].toInt()==0) table->item(index,6)->setText("—");
                    table->item(index,6)->setTextAlignment(Qt::AlignCenter);
                    table->item(index,8)->setTextAlignment(Qt::AlignCenter);
                }
                if(it.key()=="users") {
                    auto state=table->item(index,4);
                    bool live=row[4].toInt()==1;
                    state->setText(live?"正常":"已注销");
                    state->setForeground(live?QColor("#2f7654"):QColor("#116953"));
                }
                if(it.key()=="loans") {
                    if(table->item(index,8)->text()=="已逾期") {
                        auto due=QDateTime::fromString(row[5].toString(),"yyyy-MM-dd HH:mm");
                        if(due.isValid()) {
                            int late=int(due.date().daysTo(QDate::currentDate()));
                            if(late>0) table->item(index,8)->setText(QString("已逾期 %1 天").arg(late));
                        }
                    }
                    double fine=row[9].toDouble();
                    table->item(index,9)->setText(fine>0?QString("¥%1").arg(fine,0,'f',2):QString("—"));
                }
                if(table->item(index,0)->text()==previous) selected=index;
            }
            if(table->rowCount()) table->selectRow(selected);
            counts[it.key()]->setText(QString("%1 条记录").arg(table->rowCount()));
            showDetail(it.key());
        }
        fillMy();
    }

    void buildHome() {
        if(!home)return;
        int prevScroll=home->verticalScrollBar()?home->verticalScrollBar()->value():0;
        auto sheet=new QWidget;
        sheet->setObjectName("transparentPage");
        home->setWidget(sheet);
        auto outer=new QVBoxLayout(sheet);
        outer->setContentsMargins(0,0,0,0);
        outer->setSpacing(0);

        // 1. Edge-to-edge full-bleed Hero matching Web index.html
        auto hero=new campus::CampusFullHero(":/campus/img05.jpg",376,true,0.5,0.44);
        auto heroLay=new QVBoxLayout(hero);
        heroLay->setContentsMargins(32,36,32,32);
        heroLay->setSpacing(10);
        heroLay->setAlignment(Qt::AlignCenter);

        auto wm=new campus::CampusWordmark(true,62);
        heroLay->addWidget(wm,0,Qt::AlignHCenter);

        auto heroTitle=new QLabel("书香致远，阅见世界");
        heroTitle->setAlignment(Qt::AlignCenter);
        heroTitle->setStyleSheet("font:bold 25pt 'SimSun','宋体'; color:#ffffff; letter-spacing:4px;");
        heroLay->addWidget(heroTitle);

        auto heroSub=new QLabel("博学 · 审问 · 慎思 · 明辨 · 笃行");
        heroSub->setAlignment(Qt::AlignCenter);
        heroSub->setStyleSheet("color:#f6e2b4; font-size:10.5pt; letter-spacing:3.5px; padding-bottom:10px;");
        heroLay->addWidget(heroSub);

        // Floating white pill search bar
        auto pill=new QFrame;
        pill->setObjectName("heroSearchPill");
        pill->setFixedSize(630,54);
        pill->setStyleSheet(
            "QFrame#heroSearchPill { background:rgba(255,255,255,248); border-radius:27px; border:1px solid rgba(255,255,255,230); }"
            "QFrame#heroSearchPill QComboBox { background:transparent; border:0; border-right:1px solid #dce6e1; border-radius:0; padding:0 12px 0 18px; color:#233d37; font-size:10pt; min-width:86px; }"
            "QFrame#heroSearchPill QLineEdit { background:transparent; border:0; padding:0 14px; color:#203832; font-size:10pt; }"
            "QFrame#heroSearchPill QPushButton { background:#116953; color:#ffffff; border:0; border-radius:21px; padding:0 26px; font:bold 10.5pt 'Microsoft YaHei UI'; letter-spacing:2px; min-height:42px; }"
            "QFrame#heroSearchPill QPushButton:hover { background:#1d8067; }"
        );
        auto pillLay=new QHBoxLayout(pill);
        pillLay->setContentsMargins(6,6,6,6);
        pillLay->setSpacing(4);
        auto fieldBox=new QComboBox;
        fieldBox->addItems({"题名","作者","ISBN","全部"});
        pillLay->addWidget(fieldBox);
        auto heroInput=new QLineEdit;
        heroInput->setPlaceholderText("检索馆藏：书名、作者、ISBN 或出版社");
        pillLay->addWidget(heroInput,1);
        auto heroGo=new QPushButton("搜索");
        heroGo->setCursor(Qt::PointingHandCursor);
        pillLay->addWidget(heroGo);
        auto runHeroSearch=[this,heroInput]{
            resetFilters(heroInput->text().trimmed());
            tabs->setCurrentIndex(1);
            trackCurrentSearch();
        };
        connect(heroGo,&QPushButton::clicked,this,runHeroSearch);
        connect(heroInput,&QLineEdit::returnPressed,this,runHeroSearch);
        heroLay->addWidget(pill,0,Qt::AlignHCenter);

        auto heroMeta=new QLabel("馆藏检索 · 预约借阅 · 在线续借");
        heroMeta->setAlignment(Qt::AlignCenter);
        heroMeta->setStyleSheet("color:rgba(232,244,238,225); font-size:9pt; letter-spacing:1.5px; padding-top:4px;");
        heroLay->addWidget(heroMeta);
        outer->addWidget(hero);

        // 2. Crisp white subbar matching Web
        auto subbar=new QFrame;
        subbar->setFixedHeight(44);
        subbar->setStyleSheet("background:#ffffff; border:0; border-bottom:1px solid #dce6e1;");
        auto subLay=new QHBoxLayout(subbar);
        subLay->setContentsMargins(48,0,48,0);
        auto subLeft=new QLabel("开放时间：周一至周日 7:30–22:30");
        subLeft->setStyleSheet("background:transparent; color:#526d65; font-size:9pt;");
        auto subRight=new QLabel("博学 · 审问 · 慎思 · 明辨 · 笃行");
        subRight->setStyleSheet("background:transparent; color:#526d65; font-size:9pt; letter-spacing:1.2px;");
        subLay->addWidget(subLeft);
        subLay->addStretch();
        subLay->addWidget(subRight);
        outer->addWidget(subbar);

        // 3. Centered main container (max-width 1240px for spacious Web alignment)
        auto centerWrap=new QWidget;
        centerWrap->setObjectName("transparentPage");
        auto centerH=new QHBoxLayout(centerWrap);
        centerH->setContentsMargins(40,22,40,34);
        centerH->setSpacing(0);
        auto body=new QWidget;
        body->setObjectName("transparentPage");
        body->setMaximumWidth(1240);
        body->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
        auto stack=new QVBoxLayout(body);
        stack->setContentsMargins(0,0,0,0);
        stack->setSpacing(18);
        centerH->addStretch(1);
        centerH->addWidget(body,100);
        centerH->addStretch(1);
        outer->addWidget(centerWrap,1);
        {
            int overdue=0, soon=0, arrived=0;
            for(const auto &lv:snapshot["loans"].toArray()) {
                auto lr=lv.toArray();
                if(!lr[6].isNull()) continue;
                QString st=lr[8].toString();
                if(st=="已逾期") ++overdue;
                else if(st=="即将到期") ++soon;
            }
            for(const auto &hv:snapshot["holds"].toArray()) {
                if(!hv.toArray()[3].isNull()) ++arrived;
            }
            if(overdue>0 || soon>0 || arrived>0) {
                QStringList parts;
                if(overdue>0) parts<<QString("<b>%1</b> 本已逾期").arg(overdue);
                if(soon>0) parts<<QString("<b>%1</b> 本即将到期").arg(soon);
                if(arrived>0) parts<<QString("<b>%1</b> 本预约已到书").arg(arrived);
                auto alert=new QFrame;
                alert->setObjectName("alertBar");
                bool danger=overdue>0;
                alert->setStyleSheet(danger
                    ? "QFrame#alertBar { background:#fdf0ee; border:1px solid #ecc6c0; border-radius:10px; }"
                      "QFrame#alertBar QLabel { background:transparent; color:#99261b; font-size:9.5pt; }"
                      "QFrame#alertBar QPushButton { background:#b42318; color:#ffffff; border:0; border-radius:6px; padding:5px 14px; font-size:9pt; }"
                      "QFrame#alertBar QPushButton:hover { background:#912018; }"
                    : "QFrame#alertBar { background:#fef8e7; border:1px solid #ebd8a7; border-radius:10px; }"
                      "QFrame#alertBar QLabel { background:transparent; color:#805514; font-size:9.5pt; }"
                      "QFrame#alertBar QPushButton { background:#9a621a; color:#ffffff; border:0; border-radius:6px; padding:5px 14px; font-size:9pt; }"
                      "QFrame#alertBar QPushButton:hover { background:#7d4e14; }");
                auto al=new QHBoxLayout(alert);
                al->setContentsMargins(18,11,16,11);
                auto msg=new QLabel(QString("提醒：当前有 %1，请及时处理。").arg(parts.join("、")));
                msg->setTextFormat(Qt::RichText);
                msg->setWordWrap(true);
                al->addWidget(msg,1);
                auto goMy=new QPushButton("前往「我的借阅」");
                goMy->setCursor(Qt::PointingHandCursor);
                connect(goMy,&QPushButton::clicked,this,[this]{ tabs->setCurrentIndex(2); });
                al->addWidget(goMy);
                stack->addWidget(alert);
            }
        }
        auto heading=[&](QString text){
            auto label=new QLabel(text);label->setTextFormat(Qt::PlainText);label->setObjectName("heading");stack->addWidget(label);
        };
        auto drawBook=[this](QWidget *parent,const QJsonArray &row,int width){
            auto art=new QLabel(parent);art->setFixedSize(width,width*4/3);
            displayCover(row,art);return art;
        };
        auto books=snapshot["books"].toArray();
        QHash<int,QJsonArray> byId;
        for(auto book:books) byId.insert(book.toArray()[0].toInt(),book.toArray());
        QList<QJsonArray> ranked;
        for(auto id:snapshot["recommendations"].toArray())
            if(byId.contains(id.toInt())) ranked.append(byId.value(id.toInt()));
        auto openBook=[this](QString isbn){
            resetFilters(isbn);tabs->setCurrentIndex(1);
            if(!bookList) return;
            for(int i=0;i<bookList->count();++i) {
                auto row=bookList->item(i)->data(Qt::UserRole).toJsonArray();
                if(row.size()>1 && row[1].toString()==isbn) {
                    bookList->setCurrentRow(i);
                    trackBookView(row[0].toInt());
                    break;
                }
            }
        };
        QList<QJsonArray> saved;
        for(const auto &b:books) if(favorites.contains(b.toArray()[0].toInt()) && b.toArray()[9].toInt()) saved.append(b.toArray());
        if(!saved.isEmpty()) {
            heading("我的书单 · 稍后阅读");
            auto shelf=new QHBoxLayout; stack->addLayout(shelf);
            for(const auto &row:saved) {
                auto tile=new QToolButton(sheet); tile->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); tile->setText(row[2].toString());
                tile->setIcon(QIcon(jacket(row))); tile->setIconSize(QSize(82,110)); tile->setFixedSize(150,150); tile->setToolTip("点击确认借阅");
                connect(tile,&QToolButton::clicked,this,[this,row]{
                    if(QMessageBox::question(this,"确认借阅",QString("现在借阅《%1》吗？").arg(row[2].toString()),QMessageBox::Yes|QMessageBox::No)==QMessageBox::Yes) {
                        try { request({{"op","borrow"},{"token",token},{"id",row[0].toInt()}}); refresh(); QMessageBox::information(this,"借阅成功","已从书单确认借阅。"); }
                        catch(const Failure &e){ QMessageBox::warning(this,"借阅失败",e.message); }
                    }
                });
                shelf->addWidget(tile);
            }
            shelf->addStretch();
        }
        heading(snapshot["recommendationTitle"].toString("本馆推荐"));
        if(!ranked.isEmpty()){
            auto row=ranked.takeFirst();
            auto feature=new campus::CampusFeatureCard(":/campus/img07.jpg");
            auto band=new QHBoxLayout(feature);band->setContentsMargins(28,18,28,18);band->setSpacing(28);
            band->addWidget(drawBook(feature,row,116));
            auto meta=new QVBoxLayout;meta->setSpacing(6);band->addLayout(meta,1);
            auto title=new QLabel(row[2].toString());title->setTextFormat(Qt::PlainText);
            title->setWordWrap(true);title->setObjectName("masthead");meta->addWidget(title);
            auto by=new QLabel(row[3].toString()+"   ·   可借 "+row[5].toVariant().toString()+" 册");by->setTextFormat(Qt::PlainText);meta->addWidget(by);
            auto blurb=media(row[0].toInt())["intro"].toString();
            if(!blurb.isEmpty()){auto excerpt=new QLabel(blurb.left(110));excerpt->setTextFormat(Qt::PlainText);excerpt->setWordWrap(true);meta->addWidget(excerpt);}
            meta->addStretch();
            auto go=new QPushButton("查看馆藏");go->setMinimumHeight(34);go->setCursor(Qt::PointingHandCursor);meta->addWidget(go,0,Qt::AlignLeft);
            connect(go,&QPushButton::clicked,this,[openBook,row]{openBook(row[1].toString());});
            stack->addWidget(feature);
        }else stack->addWidget(new QLabel("暂无新的可借推荐，可在馆藏检索中查看全部图书。"));
        heading("热门书目 · 综合热度榜（借阅×3 + 收藏×2 + 搜索/查看×1）");
        auto hot=snapshot["hotBooks"].toArray();
        if(hot.isEmpty()) stack->addWidget(new QLabel("暂无热度记录"));
        auto chart=new QVBoxLayout;
        chart->setSpacing(3);
        stack->addLayout(chart);
        int peak=hot.isEmpty()?1:qMax(1,hot.first().toArray()[1].toInt());
        for(int i=0;i<hot.size();++i) {
            const auto entry=hot[i].toArray();
            const auto book=byId.value(entry[0].toInt());
            if(book.isEmpty()) continue;
            const QString title=book[2].toString();
            const int stock=book[5].toInt(), score=entry[1].toInt();
            const int loanCnt=entry.size()>2?entry[2].toInt():0;
            const int favCnt=entry.size()>3?entry[3].toInt():0;
            const int searchCnt=entry.size()>4?entry[4].toInt():0;
            const QString availability=stock?QString("可借 %1 册").arg(stock):"查看预约";
            auto button=new QToolButton;
            button->setObjectName("rankBook");
            button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            button->setFixedHeight(58);
            button->setCursor(Qt::PointingHandCursor);
            button->setToolTip(QString("%1 · %2\n借阅 %3 次 · 收藏 %4 次 · 搜索/查看 %5 次 · 综合热度 %6")
                                   .arg(title,book[3].toString()).arg(loanCnt).arg(favCnt).arg(searchCnt).arg(score));
            button->setAccessibleName(QString("第 %1 名，%2，综合热度 %3，%4").arg(i+1).arg(title).arg(score).arg(availability));
            auto line=new QHBoxLayout(button);
            line->setContentsMargins(16,5,18,5);
            line->setSpacing(14);
            auto rank=new QLabel(QString::number(i+1));
            rank->setObjectName(i<3?"leader":"rank");
            rank->setFixedWidth(28);
            rank->setAlignment(Qt::AlignCenter);
            line->addWidget(rank);
            auto art=new QLabel;
            art->setFixedSize(34,46);
            art->setAlignment(Qt::AlignCenter);
            displayCover(book,art);
            line->addWidget(art);
            auto name=new QLabel;
            name->setTextFormat(Qt::PlainText);
            name->setFixedWidth(210);
            name->setText(name->fontMetrics().elidedText(title,Qt::ElideRight,206));
            line->addWidget(name);
            auto bar=new QProgressBar;
            bar->setRange(0,peak);
            bar->setValue(score);
            bar->setTextVisible(false);
            bar->setFixedHeight(12);
            line->addWidget(bar,1);
            auto number=new QLabel(QString("热度 %1（借%2·藏%3·搜%4）").arg(score).arg(loanCnt).arg(favCnt).arg(searchCnt));
            number->setMinimumWidth(165);
            number->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
            line->addWidget(number);
            auto status=new QLabel(availability);
            status->setFixedWidth(94);
            status->setAlignment(Qt::AlignCenter);
            line->addWidget(status);
            for(auto child:button->findChildren<QWidget*>())
                child->setAttribute(Qt::WA_TransparentForMouseEvents);
            connect(button,&QToolButton::clicked,this,[openBook,book]{openBook(book[1].toString());});
            chart->addWidget(button);
        }
        QList<QJsonArray> classics;
        for(auto book:books)if(book.toArray()[9].toInt() && media(book.toArray()[0].toInt())["classic"].toBool())classics.append(book.toArray());
        auto shelf=[&](QString title,const QList<QJsonArray> &items){
            if(items.isEmpty())return;
            heading(title);
            auto grid=new QGridLayout;stack->addLayout(grid);
            for(int i=0;i<items.size();++i){
                const auto row=items[i];
                auto tile=new QToolButton(sheet);tile->setObjectName("shelfTile");
                tile->setToolButtonStyle(Qt::ToolButtonIconOnly);
                tile->setToolTip(row[2].toString()+" · "+row[3].toString());
                tile->setAccessibleName(tile->toolTip());
                tile->setCursor(Qt::PointingHandCursor);
                tile->setFixedSize(128,174);
                tile->setIconSize(QSize(120,166));
                tile->setIcon(QIcon(jacket(row)));
                grid->addWidget(tile,i/5,i%5,Qt::AlignCenter);
                connect(tile,&QToolButton::clicked,this,[openBook,row]{openBook(row[1].toString());});
            }
        };
        shelf("经典选读",classics);
        shelf("你可能也喜欢",ranked);
        stack->addStretch();
        outer->addWidget(new campus::CampusFooter);
        if(home->verticalScrollBar()) home->verticalScrollBar()->setValue(prevScroll);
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
                navConnBadge->setStyleSheet("background:rgba(236,156,148,54); color:#ffd2ce; border:1px solid rgba(255,180,174,100); border-radius:11px; padding:3px 10px; font-size:8.5pt;");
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
                syncFavoritesFromSnapshot();
                updateCategories();
                render();
                buildHome();
                statusLight->setConnected(true, QString("已连 %1").arg(libraryEndpointText()));
                navConnBadge->setText(libraryIsRemote() ? ("● 远程 " + libraryHost()) : "● 已连服务端");
                navConnBadge->setToolTip("当前服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(216,238,228,46); color:#b7eed6; border:1px solid rgba(183,238,214,82); border-radius:11px; padding:3px 10px; font-size:8.5pt;");
                connBanner->markConnected();
                statusBar()->showMessage(silent?"已自动同步最新数据":"已更新", silent?2000:3000);
            },
            [this](const QString &err) {
                refreshInFlight=false;
                statusLight->setConnected(false, QString("已断开 %1").arg(libraryEndpointText()));
                navConnBadge->setText("● 连接断开");
                navConnBadge->setToolTip("无法连接服务端：" + libraryEndpointText());
                navConnBadge->setStyleSheet("background:rgba(236,156,148,54); color:#ffd2ce; border:1px solid rgba(255,180,174,100); border-radius:11px; padding:3px 10px; font-size:8.5pt;");
                connBanner->markDisconnected(err);
                statusBar()->showMessage("连接断开：" + err, 5000);
            });
    }

    void act(QString op,QString key) {
        if(op=="favorite") {
            auto item=bookList?bookList->currentItem():nullptr;
            if(!item) throw Failure{"请先选择一条记录"};
            int id=item->data(Qt::UserRole).toJsonArray()[0].toInt();
            toggleFavorite(id);
            return;
        }
        Object data{{"op",op},{"token",token}};
        QList<Field> fields;
        if(op=="book") fields={{"isbn","ISBN（相同则更新）",{}},{"title","书名",{}},{"author","作者",{}},
                               {"category","分类（如 计算机）","未分类"},{"publisher","出版社",{}},{"pub_year","出版年份（如 2023）",{}}};
        else if(op=="user") {
            QStringList names,ids;
            for(auto value:snapshot["types"].toArray()) {
                auto t=value.toArray();
                names<<t[1].toString();
                ids<<QString::number(t[0].toInt());
            }
            fields={{"name","读者账号",{}},{"password","初始密码",{}},
                    {"type_id","读者类别",names.value(0),names,ids}};
        }
        else if(op=="types") {
            auto types=snapshot["types"].toArray();
            QStringList names,ids;
            for(auto value:types) {auto t=value.toArray();names<<t[1].toString();ids<<QString::number(t[0].toInt());}
            auto first=types.isEmpty()?QJsonArray{}:types.first().toArray();
            fields={{"id","读者类别",names.value(0),names,ids},
                    {"max_books","借阅上限（册）",first.at(2).toVariant().toString()},
                    {"loan_days","借期（天）",first.at(3).toVariant().toString()},
                    {"renew_count","续借次数",first.at(4).toVariant().toString()},
                    {"renew_days","续借延长（天）",first.at(5).toVariant().toString()}};
        } else {
            if(key=="books") {
                auto item=bookList?bookList->currentItem():nullptr;
                if(!item) throw Failure{"请先选择一条记录"};
                auto row=item->data(Qt::UserRole).toJsonArray();
                if(op=="media"){editMedia(row);return;}
                data["id"]=row[0].toInt();
            } else {
                auto t=tables[key];
                if(!t || t->currentRow()<0) throw Failure{"请先选择一条记录"};
                auto cell=t->item(t->currentRow(),0);
                if(!cell) throw Failure{"请先选择一条记录"};
                data["id"]=cell->text().toInt();
            }
            if(op=="copies") fields={{"count","新增册数（1–100）","1"}};
        }
        if(!fields.isEmpty() && !form(this,"填写信息",fields,data)) return;
        if(op=="bookoff" || op=="bookon") {
            const auto answer=QMessageBox::question(this,op=="bookoff"?"确认注销书目":"确认恢复书目",
                op=="bookoff"?"注销后该书目会移到列表末尾并显示为灰色，确定继续吗？":"确定恢复这条书目吗？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
            if(answer!=QMessageBox::Yes) return;
        }
        if(op=="borrow" || op=="reserve") {
            auto item=bookList?bookList->currentItem():nullptr;
            QString bTitle=item?item->data(Qt::UserRole).toJsonArray()[2].toString():QString("所选图书");
            auto ans=QMessageBox::question(this,op=="borrow"?"确认借阅":"确认预约",
                op=="borrow"?QString("确定借阅《%1》吗？").arg(bTitle):QString("确定预约《%1》吗？到书后将优先为您保留。").arg(bTitle),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes);
            if(ans!=QMessageBox::Yes) return;
        }
        auto res=request(data);
        refresh(true);
        QString title="操作成功", message="操作已完成。";
        if(op=="borrow") {
            title="借阅成功";
            QString due=res.value("due").toString();
            message=due.isEmpty()?"借阅成功！请在“我的借阅”中查看应还日期。":QString("借阅成功！\n应还日期：%1\n你可以在“我的借阅”中随时续借或归还。").arg(due);
        } else if(op=="reserve") {
            title="预约已登记";
            message="预约成功！图书到书后会自动分配并显示“借阅”按钮，请留意“我的借阅”。";
        } else if(op=="copies") { title="入藏成功"; message="已增加馆藏册。"; }
        else if(op=="book") { title="保存成功"; message="书目信息已保存。"; }
        else if(op=="user") { title="创建成功"; message="读者账号已创建。"; }
        else if(op=="bookoff") { title="已注销"; message="书目已注销。"; }
        else if(op=="bookon") { title="已恢复"; message="书目已恢复。"; }
        else if(op=="useroff") { title="已注销"; message="读者已注销。"; }
        else if(op=="useron") { title="已恢复"; message="读者已恢复。"; }
        else if(op=="types") { title="已更新"; message="读者类别已更新。"; }
        statusBar()->showMessage(message,8000);
        QMessageBox::information(this,title,message);
    }

    void page(QString key,QString title,QStringList columns,QList<QPair<QString,QString>> actions) {
        auto panel=new QWidget;
        panel->setObjectName("transparentPage");
        auto outer=new QVBoxLayout(panel);
        outer->setContentsMargins(0,0,0,0);
        outer->setSpacing(0);

        auto ph=new campus::CampusFullHero(":/campus/img05.jpg",108,false,0.5,0.46);
        auto phLay=new QVBoxLayout(ph);
        phLay->setContentsMargins(48,18,48,16);
        phLay->setSpacing(4);
        auto crumb=new QLabel("首页  /  "+title);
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
        layout->setSpacing(12);
        outer->addWidget(inner,1);

        auto top=new QHBoxLayout;
        counts[key]=new QLabel;
        counts[key]->setObjectName("caption");
        top->addWidget(counts[key]);
        top->addStretch();
        layout->addLayout(top);
        if(key=="books") {
            search->setPlaceholderText("搜索书名、作者或 ISBN");
            search->setClearButtonEnabled(true);
            categoryFilter->setAccessibleName("图书分类");
            categoryFilter->setMinimumWidth(140);
            categoryFilter->setMaximumWidth(210);
            sortOrder->addItem("默认排序",0);
            sortOrder->addItem("按热度",1);
            sortOrder->addItem("书名首字母",2);
            sortOrder->addItem("作者首字母",3);
            sortOrder->addItem("按我的喜好",4);
            sortOrder->setMinimumWidth(125);
            auto filters=new QHBoxLayout;
            auto reset=new QPushButton("重置");
            reset->setObjectName("secondary");
            filters->addWidget(categoryFilter);
            filters->addWidget(sortOrder);
            filters->addWidget(search,1);
            filters->addWidget(availableOnly);
            filters->addWidget(reset);
            layout->addLayout(filters);
            connect(search,&QLineEdit::textChanged,this,[this]{
                renderBookCards();
                searchTrackTimer->start();
            });
            connect(search,&QLineEdit::returnPressed,this,[this]{
                searchTrackTimer->stop();
                trackCurrentSearch();
            });
            connect(categoryFilter,&QComboBox::currentIndexChanged,this,&Library::renderBookCards);
            connect(availableOnly,&QCheckBox::toggled,this,&Library::renderBookCards);
            connect(sortOrder,QOverload<int>::of(&QComboBox::currentIndexChanged),this,&Library::renderBookCards);
            connect(reset,&QPushButton::clicked,this,[this]{resetFilters();});
        }
        QWidget *view=nullptr;
        if(key=="books") {
            auto list=new QListWidget;
            list->setObjectName("bookList");
            list->setSelectionMode(QAbstractItemView::SingleSelection);
            list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
            list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            list->setFrameShape(QFrame::NoFrame);
            list->setSpacing(6);
            list->setUniformItemSizes(false);
            bookList=list;
            view=list;
            connect(list,&QListWidget::currentRowChanged,this,[this,key](int){
                updateCardSelection();
                showDetail(key);
                if(auto it=bookList->currentItem())
                    trackBookView(it->data(Qt::UserRole).toJsonArray()[0].toInt());
            });
        } else {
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
            table->verticalHeader()->setDefaultSectionSize(52);
            if(key=="loans") for(int i:{0,3,4,6,7}) table->hideColumn(i);
            if(key=="users") for(int i:{0,3}) table->hideColumn(i);
            view=table;
            connect(table,&QTableWidget::currentCellChanged,this,[this,key]{showDetail(key);});
        }
        auto split=new QSplitter;
        split->setChildrenCollapsible(false);
        split->addWidget(view);
        auto card=new QFrame;
        card->setObjectName("record");
        card->setMinimumWidth(265);
        auto details=new QVBoxLayout(card);
        details->setContentsMargins(20,20,20,20);
        auto heading=new QLabel(key=="books"?"书目详情":"记录详情");
        heading->setObjectName("caption");
        details->addWidget(heading);
        if(key=="books") {cover->setFixedSize(150,200);details->addWidget(cover);}
        auto name=new QLabel;
        name->setTextFormat(Qt::PlainText);
        name->setWordWrap(true);
        name->setObjectName("heading");
        detailTitles[key]=name;
        details->addWidget(name);
        detailBodies[key]=new QLabel;
        detailBodies[key]->setWordWrap(true);
        details->addWidget(detailBodies[key]);
        details->addStretch();
        auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(card);split->addWidget(scroll);
        split->setSizes({700,330});
        split->setStretchFactor(0,1);
        layout->addWidget(split,1);
        auto bar=new QHBoxLayout;
        layout->addLayout(bar);
        for(auto action:actions) {
            auto button=new QPushButton(action.second);
            if(action.first=="reserve") button->setObjectName("secondary");
            if(action.first=="book" || action.first=="types" || action.first=="user") bar->addWidget(button);
            else {
                details->addWidget(button);
                selectionActions[key].append(button);
            }
            connect(button,&QPushButton::clicked,this,[this,key,action]{
                try {act(action.first,key);} catch(const Failure &e){QMessageBox::warning(this,"操作提示",e.message);}
            });
        }
        bar->addStretch();
        tabs->addTab(panel,title);
    }

    QLabel *sectionLabel(const QString &text) {
        auto label=new QLabel(text);
        label->setObjectName("sectionTitle");
        return label;
    }

    QTableWidget *makeMiniTable(QStringList columns) {
        auto table=new QTableWidget(0,columns.size());
        table->setHorizontalHeaderLabels(columns);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setAlternatingRowColors(true);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->setShowGrid(false);
        table->verticalHeader()->hide();
        table->verticalHeader()->setDefaultSectionSize(40);
        table->setMinimumHeight(132);
        return table;
    }

    QWidget *buildMyPage() {
        auto outerPage=new QWidget;
        outerPage->setObjectName("transparentPage");
        auto outerLay=new QVBoxLayout(outerPage);
        outerLay->setContentsMargins(0,0,0,0);
        outerLay->setSpacing(0);

        auto ph=new campus::CampusFullHero(":/campus/img05.jpg",108,false,0.5,0.46);
        auto phLay=new QVBoxLayout(ph);
        phLay->setContentsMargins(48,18,48,16);
        phLay->setSpacing(4);
        auto crumb=new QLabel("首页  /  我的借阅");
        crumb->setStyleSheet("color:rgba(220,235,228,215); font-size:8.5pt;");
        phLay->addWidget(crumb);
        auto phTitle=new QLabel("我的借阅");
        phTitle->setStyleSheet("font:bold 20pt 'SimSun','宋体'; color:#ffffff; letter-spacing:2px;");
        phLay->addWidget(phTitle);
        outerLay->addWidget(ph);

        auto page=new QWidget;
        page->setObjectName("transparentPage");
        auto layout=new QHBoxLayout(page);
        layout->setContentsMargins(44,24,44,20);
        layout->setSpacing(24);
        outerLay->addWidget(page,1);

        auto card=new campus::CampusReaderCard;
        card->setFixedWidth(258);
        auto box=new QVBoxLayout(card);
        box->setContentsMargins(26,26,26,24);
        box->setSpacing(6);

        box->addWidget(new campus::CampusCrest(54,true));
        box->addSpacing(6);

        myName=new QLabel("读者");
        myName->setObjectName("readerName");
        box->addWidget(myName);

        myType=new QLabel("—");
        myType->setObjectName("readerMeta");
        box->addWidget(myType);

        box->addSpacing(16);
        auto divider=new QFrame;
        divider->setObjectName("cardDivider");
        divider->setFixedHeight(1);
        box->addWidget(divider);
        box->addSpacing(14);

        auto quotaTitle=new QLabel("可借额度");
        quotaTitle->setObjectName("readerLabel");
        box->addWidget(quotaTitle);

        myQuota=new QLabel("0 / 5");
        myQuota->setObjectName("readerQuota");
        box->addWidget(myQuota);

        myRule=new QLabel("借期 30 天<br>可续借 1 次");
        myRule->setObjectName("readerMeta");
        myRule->setTextFormat(Qt::RichText);
        myRule->setWordWrap(true);
        box->addWidget(myRule);

        box->addStretch();
        layout->addWidget(card);

        auto right=new QWidget;
        auto rbox=new QVBoxLayout(right);
        rbox->setContentsMargins(0,0,0,0);
        rbox->setSpacing(10);

        rbox->addWidget(sectionLabel("当前借阅"));
        auto current=makeMiniTable({"书名","借出日期","应还日期","续借","操作"});
        tables["myLoans"]=current;
        current->horizontalHeader()->setSectionResizeMode(4,QHeaderView::Fixed);
        current->setColumnWidth(4,150);
        rbox->addWidget(current,1);

        rbox->addWidget(sectionLabel("我的预约"));
        auto holds=makeMiniTable({"书名","状态","保留至","操作"});
        tables["myHolds"]=holds;
        holds->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Fixed);
        holds->setColumnWidth(3,160);
        rbox->addWidget(holds,1);

        rbox->addWidget(sectionLabel("借阅历史"));
        auto history=makeMiniTable({"书名","借出日期","归还日期","续借"});
        tables["myHistory"]=history;
        rbox->addWidget(history,1);

        layout->addWidget(right,1);

        auto scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(outerPage);
        return scroll;
    }

    void fillMy() {
        auto me=snapshot["me"].toArray();
        int limit=5, days=30, renews=1;
        if(!me.isEmpty()) {
            auto m=me.first().toArray();
            limit=m[2].toInt(); days=m[3].toInt(); renews=m[4].toInt();
            if(myName) myName->setText(m[0].toString());
            if(myType) myType->setText(m[1].toString());
            if(myRule) myRule->setText(QString("借期 %1 天<br>可续借 %2 次")
                .arg(days).arg(renews));
        }
        auto loans=snapshot["loans"].toArray();
        QList<QJsonArray> current,history;
        for(const auto &v:loans) {
            auto row=v.toArray();
            if(row[6].isNull()) current.append(row); else history.append(row);
        }
        if(myQuota) myQuota->setText(QString("%1 / %2").arg(current.size()).arg(limit));

        auto fill=[&](QTableWidget *table,const QList<QJsonArray> &rows,auto mapper){
            if(!table) return;
            QSignalBlocker block(table);
            table->setRowCount(0);
            if(rows.isEmpty()) {
                table->insertRow(0);
                table->setItem(0,0,new QTableWidgetItem("暂无记录"));
                for(int j=1;j<table->columnCount();++j) table->setItem(0,j,new QTableWidgetItem(""));
                return;
            }
            for(const auto &row:rows) {
                int i=table->rowCount();
                table->insertRow(i);
                auto cells=mapper(row);
                for(int j=0;j<table->columnCount();++j)
                    table->setItem(i,j,new QTableWidgetItem(j<cells.size()?cells[j]:"—"));
            }
        };

        auto loanTable=tables.value("myLoans");
        if(loanTable) {
            QSignalBlocker block(loanTable);
            loanTable->setRowCount(0);
            if(current.isEmpty()) {
                loanTable->insertRow(0);
                loanTable->setItem(0,0,new QTableWidgetItem("暂无在借图书"));
                for(int j=1;j<loanTable->columnCount();++j) loanTable->setItem(0,j,new QTableWidgetItem(""));
            }
            for(const auto &l:current) {
                int i=loanTable->rowCount();
                loanTable->insertRow(i);
                QString status=l[8].toString();
                double fine=l[9].toDouble();
                QString dueText=l[5].toString();
                if(status=="已逾期") {
                    dueText+=fine>0?QString("（已逾期 · 滞纳金 ¥%1）").arg(fine,0,'f',2):QString("（已逾期）");
                } else if(status=="即将到期") {
                    dueText+=QString("（即将到期）");
                }
                auto titleItem=new QTableWidgetItem(l[2].toString());
                auto borrowItem=new QTableWidgetItem(l[4].toString());
                auto dueItem=new QTableWidgetItem(dueText);
                auto renewItem=new QTableWidgetItem(QString("%1 / %2").arg(l[7].toInt()).arg(renews));
                if(status=="已逾期" || status=="即将到期") {
                    QColor bg(status=="已逾期"?"#fff2f1":"#fffaf0");
                    QColor fg(status=="已逾期"?"#b42318":"#9a621a");
                    QFont bold=dueItem->font(); bold.setBold(true);
                    dueItem->setFont(bold);
                    dueItem->setForeground(fg);
                    for(auto *cell:{titleItem,borrowItem,dueItem,renewItem}) cell->setBackground(bg);
                }
                loanTable->setItem(i,0,titleItem);
                loanTable->setItem(i,1,borrowItem);
                loanTable->setItem(i,2,dueItem);
                loanTable->setItem(i,3,renewItem);
                int loanId=l[0].toInt();
                auto actions=new QWidget;
                actions->setObjectName("actionCell");
                auto box=new QHBoxLayout(actions);
                box->setContentsMargins(0,0,0,0);
                box->setSpacing(6);
                auto renewButton=new QPushButton("续借");
                renewButton->setObjectName("miniBtn");
                renewButton->setFixedHeight(26);
                connect(renewButton,&QPushButton::clicked,this,[this,loanId,l]{
                    if(QMessageBox::question(this,"确认续借",QString("确定续借《%1》吗？").arg(l[2].toString()),QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes)==QMessageBox::Yes)
                        doLoanAction("renew",loanId);
                });
                auto backButton=new QPushButton("归还");
                backButton->setObjectName("miniBtnGhost");
                backButton->setFixedHeight(26);
                connect(backButton,&QPushButton::clicked,this,[this,loanId,l]{
                    if(QMessageBox::question(this,"确认归还",QString("确定归还《%1》吗？").arg(l[2].toString()),QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes)==QMessageBox::Yes)
                        doLoanAction("return",loanId);
                });
                box->addWidget(renewButton);
                box->addWidget(backButton);
                box->addStretch();
                loanTable->setCellWidget(i,4,actions);
            }
        }
        QList<QJsonArray> holdRows;
        for(const auto &v:snapshot["holds"].toArray()) holdRows.append(v.toArray());
        fill(tables.value("myHolds"),holdRows,[](const QJsonArray &h){
            return QStringList{h[2].toString(),
                               h[3].isNull()?"排队中":"已到书",
                               h[4].isNull()?"—":h[4].toString()};
        });
        fill(tables.value("myHistory"),history,[](const QJsonArray &l){
            return QStringList{l[2].toString(), l[4].toString(), l[6].toString(), QString::number(l[7].toInt())};
        });
        auto currentTable=tables.value("myLoans");
        if(currentTable) {
            for(int i=0;i<currentTable->rowCount() && i<current.size();++i) {
                if(auto cell=currentTable->item(i,0))
                    cell->setData(Qt::UserRole,current[i][0].toInt());
            }
        }
        auto holdTable=tables.value("myHolds");
        if(holdTable) {
            for(int i=0;i<holdTable->rowCount() && i<holdRows.size();++i) {
                auto hold=holdRows[i];
                auto actions=new QWidget;
                auto box=new QHBoxLayout(actions);
                box->setContentsMargins(2,2,2,2);
                if(!hold[3].isNull()) {
                    auto collect=new QPushButton("借阅");
                    collect->setObjectName("miniBtn");
                    connect(collect,&QPushButton::clicked,this,[this,hold]{doLoanAction("borrow",hold[5].toInt());});
                    box->addWidget(collect);
                }
                auto cancel=new QPushButton("取消");
                cancel->setObjectName("miniBtnGhost");
                connect(cancel,&QPushButton::clicked,this,[this,hold]{
                    if(QMessageBox::question(this,"取消预约","确定取消这条预约吗？")==QMessageBox::Yes)
                        doLoanAction("cancel",hold[0].toInt());
                });
                box->addWidget(cancel);
                holdTable->setCellWidget(i,3,actions);
            }
        }
    }

    void doLoanAction(const QString &op,int id) {
        try {
            auto res=request({{"op",op},{"token",token},{"id",id}});
            refresh(true);
            QString title="操作成功", msg="操作已完成。";
            if(op=="borrow") {
                title="借阅成功";
                QString due=res.value("due").toString();
                msg=due.isEmpty()?"图书已加入你的当前借阅，请留意应还日期。"
                                 :QString("图书已加入你的当前借阅！\n应还日期：%1\n你可以在“我的借阅”中续借或归还。").arg(due);
            } else if(op=="renew") {
                title="续借成功";
                QString due=res.value("due").toString();
                msg=due.isEmpty()?"续借成功，应还日期已顺延。":QString("续借成功！\n新的应还日期：%1").arg(due);
            } else if(op=="return") {
                title="归还成功";
                double fine=res.value("fine").toDouble();
                msg=fine>0.001?QString("图书已归还！\n本次产生逾期滞纳金 ¥%1，请联系馆员结清。").arg(fine,0,'f',2)
                              :"图书已成功归还，感谢按时还书！";
            } else if(op=="cancel") {
                title="已取消预约";
                msg="预约记录已取消。";
            }
            statusBar()->showMessage(msg,8000);
            QMessageBox::information(this,title,msg);
        } catch(const Failure &e){ QMessageBox::warning(this,"操作提示",e.message); }
    }

public:
    bool wantsSwitch() const { return switchRequested; }
    Library(Object login,QString name):token(login["token"].toString()) {
        bool admin=login["admin"].toBool();
        setWindowTitle("中大图书馆 · "+name);
        auto screen=QGuiApplication::primaryScreen();
        auto area=screen?screen->availableGeometry():QRect(0,0,1560,960);
        resize(qMin(1560,int(area.width()*0.94)),qMin(960,int(area.height()*0.92)));
        setMinimumSize(qMin(1100,area.width()),qMin(680,area.height()));
        auto central=new QWidget;
        setCentralWidget(central);
        auto layout=new QVBoxLayout(central);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(0);

        // Top navbar matching Web header 1:1 (full-bleed deep green + horizontal links + status pill)
        auto appbar=new QFrame;
        appbar->setObjectName("appbar");
        appbar->setFixedHeight(72);
        appbar->setStyleSheet("QFrame#appbar { background:#103e36; border-bottom:1px solid rgba(226,191,121,64); }");
        auto bar=new QHBoxLayout(appbar);
        bar->setContentsMargins(42,0,42,0);
        bar->setSpacing(14);
        bar->addWidget(new campus::CampusWordmark(true,36));
        auto barSep=new QFrame;
        barSep->setFixedSize(1,22);
        barSep->setStyleSheet("background:rgba(255,255,255,70); border:0;");
        bar->addWidget(barSep);
        auto masthead=new QLabel("图书馆");
        masthead->setObjectName("masthead");
        masthead->setStyleSheet("font:bold 15pt 'SimSun','宋体'; color:#ffffff; letter-spacing:2.5px;");
        bar->addWidget(masthead);
        bar->addStretch();

        // Horizontal nav tabs placeholder (populated once tabs are added)
        auto navBox=new QHBoxLayout;
        navBox->setSpacing(22);
        bar->addLayout(navBox);

        auto rightSep=new QFrame;
        rightSep->setFixedSize(1,20);
        rightSep->setStyleSheet("background:rgba(255,255,255,46); border:0;");
        bar->addSpacing(8);
        bar->addWidget(rightSep);
        bar->addSpacing(6);

        navConnBadge->setFixedHeight(26);
        navConnBadge->setAlignment(Qt::AlignCenter);
        navConnBadge->setStyleSheet("background:rgba(216,238,228,46); color:#b7eed6; border:1px solid rgba(183,238,214,82); border-radius:13px; padding:0 12px; font-size:8.5pt;");
        bar->addWidget(navConnBadge,0,Qt::AlignVCenter);

        auto avatar=new QLabel(name.isEmpty()?"读":name.left(1).toUpper());
        avatar->setFixedSize(30,30);
        avatar->setAlignment(Qt::AlignCenter);
        avatar->setStyleSheet("background:#1d8067; color:#ffffff; border:1px solid rgba(246,226,180,115); border-radius:15px; font-weight:bold; font-size:9.5pt;");
        bar->addWidget(avatar);

        auto userLbl=new QLabel(name);
        userLbl->setStyleSheet("color:rgba(240,248,244,235); font-size:9.5pt;");
        bar->addWidget(userLbl);

        auto button=new QPushButton("刷新");
        button->setObjectName("ghost");
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet("QPushButton#ghost { background:transparent; color:#dcece5; border:1px solid rgba(255,255,255,60); border-radius:6px; padding:5px 10px; font-size:9pt; }"
                              "QPushButton#ghost:hover { background:rgba(255,255,255,28); color:#ffffff; }");
        bar->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this]{ refresh(false); });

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
        tabs->tabBar()->hide();
        contentLayout->addWidget(tabs);
        layout->addWidget(content,1);

        using Actions=QList<QPair<QString,QString>>;
        if(!admin){home=new QScrollArea;home->setWidgetResizable(true);home->setFrameShape(QFrame::NoFrame);tabs->addTab(home,"首页");}
        page("books","馆藏检索",{"书目号","ISBN","书名","作者","分类","出版社","年份","总册数","可借"},
             admin?Actions{{"book","登记 / 更新书目"},{"media","编辑封面与简介"},{"copies","新增馆藏册"},{"bookoff","注销书目"},{"bookon","恢复书目"}}
                  :Actions{{"borrow","借书"},{"reserve","预约"},{"favorite","加入书单"}});
        tabs->addTab(buildMyPage(),"我的借阅");

        auto styleNav=[this](int activeIdx){
            for(int i=0;i<navButtons.size();++i) {
                bool on=(i==activeIdx);
                navButtons[i]->setStyleSheet(on
                    ? "QPushButton { background:transparent; color:#ffffff; border:0; border-bottom:2px solid #e2bf79; border-radius:0; padding:8px 4px; font-weight:bold; font-size:10pt; }"
                    : "QPushButton { background:transparent; color:rgba(232,244,238,205); border:0; border-bottom:2px solid transparent; border-radius:0; padding:8px 4px; font-size:10pt; }"
                      "QPushButton:hover { color:#ffffff; }");
            }
        };
        for(int i=0;i<tabs->count();++i) {
            auto nb=new QPushButton(tabs->tabText(i));
            nb->setCursor(Qt::PointingHandCursor);
            navBox->addWidget(nb);
            navButtons.append(nb);
            connect(nb,&QPushButton::clicked,this,[this,i]{ tabs->setCurrentIndex(i); });
        }
        connect(tabs,&QTabWidget::currentChanged,this,styleNav);
        styleNav(0);

        searchTrackTimer->setSingleShot(true);
        searchTrackTimer->setInterval(1200);
        connect(searchTrackTimer,&QTimer::timeout,this,[this]{ trackCurrentSearch(); });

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

        QLabel#masthead2 {font:bold 18pt 'SimSun','宋体';color:#ffffff;}

        QPushButton {background:#116953;color:white;border:0;border-radius:8px;padding:8px 20px;}
        QPushButton:hover {background:#23866c;}
        QPushButton:disabled {background:#e2ddd3;color:#a9a49a;}
        QPushButton#secondary {background:transparent;color:#116953;border:1px solid #e0d9cc;}
        QPushButton#secondary:hover {background:#eaf5ef;border-color:#116953;}
        QPushButton#secondary:disabled {background:transparent;color:#c3bcb0;border-color:#ece7de;}

        QLineEdit {background:white;border:1px solid #e0d9cc;border-radius:8px;padding:9px 12px;color:#333333;}
        QLineEdit:focus {border:1px solid #116953;}
        QComboBox {background:white;border:1px solid #e0d9cc;border-radius:8px;padding:6px 12px;color:#333333;}
        QComboBox QAbstractItemView {background:white;border:1px solid #e0d9cc;selection-background-color:#f6e7e4;selection-color:#333333;}

        QTabWidget::pane {border:0;background:transparent;}
        QWidget#transparentPage {background:transparent;}
        QTabBar::tab {background:#efe9df;border-radius:6px;margin:2px;padding:9px 16px;color:#6b6259;}
        QTabBar::tab:selected {background:#116953;color:#ffffff;}

        QListWidget#bookList {background:transparent;border:0;outline:0;}
        QListWidget#bookList::item {background:transparent;border:0;}
        QListWidget#bookList::item:selected {background:transparent;color:#333333;}
        QFrame#bookCard {background:#ffffff;border:1px solid #ece7de;border-radius:12px;}
        QFrame#bookCard:hover {border-color:#d8cfc0;background:#fffdfa;}
        QFrame#bookCard[selected="true"] {border-color:#dcb7b0;background:#eaf5ef;}
        QFrame#bookCard[disabledBook="true"] {background:#f0f1ef;border-color:#d8ddd9;}
        QFrame#bookCard[disabledBook="true"] QLabel {color:#9aa39e;}
        QFrame#bookCard QLabel {background:transparent;}
        QLabel#cardCover {background:#f3efe7;border-radius:3px;}
        QLabel#cardTitle {font:bold 13pt 'SimSun','宋体';color:#333333;}
        QLabel#cardMeta {color:#8a8378;font-size:9pt;}
        QLabel#cardTag {background:#f3efe7;color:#6b6259;border-radius:9px;padding:2px 9px;font-size:8.5pt;}
        QLabel#cardTagGreen {background:#e9f2ec;color:#2f7654;border-radius:9px;padding:2px 9px;font-size:8.5pt;}
        QLabel#cardTagGray {background:#f0ece4;color:#8a8378;border-radius:9px;padding:2px 9px;font-size:8.5pt;}
        QLabel#cardTagRed {background:#f8e9e7;color:#116953;border-radius:9px;padding:2px 9px;font-size:8.5pt;}

        QListWidget#bookList QScrollBar:vertical,
        QScrollArea QScrollBar:vertical {background:transparent;width:10px;margin:2px;}
        QListWidget#bookList QScrollBar::handle:vertical,
        QScrollArea QScrollBar::handle:vertical {background:#d8d2c7;border-radius:5px;min-height:32px;}
        QListWidget#bookList QScrollBar::handle:vertical:hover,
        QScrollArea QScrollBar::handle:vertical:hover {background:#c3bcb0;}
        QListWidget#bookList QScrollBar::add-line:vertical,
        QListWidget#bookList QScrollBar::sub-line:vertical,
        QScrollArea QScrollBar::add-line:vertical,
        QScrollArea QScrollBar::sub-line:vertical {height:0;border:0;background:none;}
        QListWidget#bookList QScrollBar::add-page:vertical,
        QListWidget#bookList QScrollBar::sub-page:vertical,
        QScrollArea QScrollBar::add-page:vertical,
        QScrollArea QScrollBar::sub-page:vertical {background:none;}

        QFrame#record {background:white;border:1px solid #d9e5df;border-radius:10px;}
        QFrame#record QLabel {background:transparent;}

        QFrame#readerCard {background:transparent;border:0;}
        QFrame#readerCard QLabel {background:transparent;color:#ffffff;}
        QFrame#readerCard QLabel#readerAvatar {background:#116953;border-radius:27px;color:#ffffff;font:bold 17pt 'SimSun','宋体';}
        QFrame#readerCard QLabel#readerName {font:bold 15pt 'SimSun','宋体';color:#ffffff;letter-spacing:2px;}
        QFrame#readerCard QLabel#readerMeta {color:#c6ddd4;font-size:9pt;line-height:1.6;}
        QFrame#readerCard QLabel#readerLabel {color:#8d96a0;font-size:9pt;letter-spacing:1px;}
        QFrame#readerCard QLabel#readerQuota {font:bold 21pt 'SimSun','宋体';color:#c7a779;}
        QFrame#cardDivider {background:rgba(255,255,255,.14);border:0;}
        QLabel#sectionTitle {font:bold 12pt 'SimSun','宋体';color:#333333;padding:2px 0;}
        QWidget#actionCell {background:transparent;}
        QPushButton#miniBtn {background:#116953;color:#ffffff;border:0;border-radius:12px;padding:2px 14px;font-size:9pt;}
        QPushButton#miniBtn:hover {background:#23866c;}
        QPushButton#miniBtnGhost {background:transparent;color:#116953;border:1px solid #e0d9cc;border-radius:12px;padding:2px 14px;font-size:9pt;}
        QPushButton#miniBtnGhost:hover {border-color:#116953;background:#eaf5ef;}
        QFrame#feature QPushButton {background:#f6e2b4;color:#163f35;}
        QFrame#feature QPushButton:hover {background:#ffecc5;}
        QFrame#feature {background:transparent;border:0;}
        QFrame#feature QLabel {background:transparent;color:#ffffff;}

        QToolButton#rankBook {background:white;border:0;border-radius:7px;}
        QToolButton#rankBook:hover, QToolButton#rankBook:focus {background:#e3f2eb;}
        QToolButton#rankBook QLabel {background:transparent;color:#193e35;}
        QLabel#leader {font:bold 14pt "Segoe UI";color:#9a621a;}
        QLabel#rank {font:bold 12pt "Segoe UI";color:#647e75;}
        QToolButton#rankBook QProgressBar {background:#e2eee9;border:0;border-radius:6px;}
        QToolButton#rankBook QProgressBar::chunk {background:#208168;border-radius:6px;}
        QToolButton#shelfTile {background:transparent;border:1px solid transparent;padding:0;}
        QToolButton#shelfTile:hover, QToolButton#shelfTile:focus {border-color:#116953;}
        QPushButton#bookLink {background:transparent;color:#116953;padding:3px;}
        QPushButton#bookLink:hover {text-decoration:underline;}

        QScrollArea {background:transparent;border:0;}
        QScrollArea > QWidget > QWidget {background:transparent;}
        QSplitter::handle {background:transparent;width:12px;}
        QDialog {background:#f4f7f5;}
        QMessageBox {background:#f4f7f5;}
    )");
    QString lastUser;
    QString serverAddr = loadSavedEndpoint();
    for(;;) {
        QString password;
        if(!campus::showLoginDialog(
                nullptr,
                "中大图书馆 · 读者登录",
                ":/campus/img07.jpg",0.5,0.42,
                "SUN YAT-SEN UNIVERSITY · 1924",
                "中大图书馆",
                "博学 · 审问 · 慎思 · 明辨 · 笃行",
                "读者登录",
                "中山大学图书馆 · 读者服务目录",
                "读者账号",
                "请输入读者账号",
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
            if(session["admin"].toBool()) {
                QMessageBox::information(nullptr,"请使用管理端","馆员账号请用 LibraryAdmin 管理端登录。");
                continue;
            }
            Library window(session,login["name"].toString());
            window.show();
            int code=app.exec();
            if(!window.wantsSwitch()) return code;
        } catch(const Failure &e){QMessageBox::warning(nullptr,"登录提示",e.message);}
    }
}


