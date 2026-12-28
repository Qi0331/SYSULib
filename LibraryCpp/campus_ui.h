#pragma once
#include <QtWidgets>
#include <QPainterPath>

namespace campus {

inline void drawCoverImage(QPainter &p, const QRectF &target, const QPixmap &pix,
                           qreal focusX = 0.5, qreal focusY = 0.5) {
    if (pix.isNull() || target.isEmpty()) return;
    const qreal tw = target.width();
    const qreal th = target.height();
    const qreal pw = pix.width();
    const qreal ph = pix.height();
    if (tw <= 0.0 || th <= 0.0 || pw <= 0.0 || ph <= 0.0) return;
    const qreal scale = qMax(tw / pw, th / ph);
    const qreal sw = qMin(pw, tw / scale);
    const qreal sh = qMin(ph, th / scale);
    const qreal maxSx = qMax(0.0, pw - sw);
    const qreal maxSy = qMax(0.0, ph - sh);
    const qreal sx = qBound(0.0, maxSx * focusX, maxSx);
    const qreal sy = qBound(0.0, maxSy * focusY, maxSy);
    p.drawPixmap(target, pix, QRectF(sx, sy, sw, sh));
}

/* Official transparent SYSU crest (white for dark #103e36 bg, emerald for light bg) */
class CampusCrest : public QWidget {
    QPixmap crest;
public:
    explicit CampusCrest(int size = 40, bool darkBg = true, QWidget *parent = nullptr)
        : QWidget(parent) {
        crest.load(darkBg ? ":/campus/crest_white.png" : ":/campus/crest_green.png");
        setAttribute(Qt::WA_TranslucentBackground);
        setStyleSheet("background:transparent;");
        setFixedSize(size, size);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        if (crest.isNull()) return;
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.drawPixmap(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), crest, QRectF(crest.rect()));
    }
};

/* Official transparent horizontal SYSU wordmark + crest */
class CampusWordmark : public QWidget {
    QPixmap logo;
public:
    explicit CampusWordmark(bool darkBg = true, int heightPx = 38, QWidget *parent = nullptr)
        : QWidget(parent) {
        logo.load(darkBg ? ":/campus/logo_horiz_white.png" : ":/campus/logo_horiz_green.png");
        setAttribute(Qt::WA_TranslucentBackground);
        setStyleSheet("background:transparent;");
        int w = logo.isNull() ? heightPx * 3 : qRound(heightPx * qreal(logo.width()) / qMax(1, logo.height()));
        setFixedSize(w, heightPx);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        if (logo.isNull()) return;
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.drawPixmap(rect(), logo);
    }
};

/* Compact campus photo vignette card (crisp native sizing for 353x265+ campus scenes) */
class CampusPhotoTile : public QFrame {
    QPixmap photo;
    QString titleText, subText;
    qreal fx = 0.5, fy = 0.5;
public:
    CampusPhotoTile(const QString &photoPath, QString title, QString sub,
                    qreal focusX = 0.5, qreal focusY = 0.5, int heightPx = 136,
                    QWidget *parent = nullptr)
        : QFrame(parent), titleText(std::move(title)), subText(std::move(sub)),
          fx(focusX), fy(focusY) {
        photo.load(photoPath);
        setFixedHeight(heightPx);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setStyleSheet("background:transparent; border:0;");
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath clip;
        clip.addRoundedRect(r, 12, 12);
        p.setClipPath(clip);
        p.fillRect(r, QColor("#103e36"));
        drawCoverImage(p, r, photo, fx, fy);

        QLinearGradient grad(0, r.top() + r.height() * 0.25, 0, r.bottom());
        grad.setColorAt(0.0, QColor(12, 46, 39, 0));
        grad.setColorAt(1.0, QColor(10, 38, 32, 224));
        p.fillRect(r, grad);

        p.setPen(Qt::white);
        QFont tf("SimSun", 12, QFont::Bold);
        tf.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
        p.setFont(tf);
        p.drawText(QRectF(16, r.bottom() - 48, r.width() - 32, 22), Qt::AlignLeft | Qt::AlignVCenter, titleText);

        p.setPen(QColor(220, 236, 228, 225));
        QFont sf("Microsoft YaHei UI", 8.5);
        p.setFont(sf);
        p.drawText(QRectF(16, r.bottom() - 26, r.width() - 32, 18), Qt::AlignLeft | Qt::AlignVCenter, subText);

        p.setClipping(false);
        p.setPen(QPen(QColor(16, 62, 54, 28), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 12, 12);
    }
};

/* Transparent North Gate archway line-art vignette (no white background) */
class ArchwayMark : public QWidget {
    QPixmap art;
    qreal opacity = 0.28;
public:
    explicit ArchwayMark(int width = 152, qreal alpha = 0.28, QWidget *parent = nullptr)
        : QWidget(parent), opacity(alpha) {
        art.load(":/campus/archway_watermark.png");
        setAttribute(Qt::WA_TranslucentBackground);
        setStyleSheet("background:transparent;");
        int h = art.isNull() ? 64 : qMax(40, width * art.height() / qMax(1, art.width()));
        setFixedSize(width, h);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        if (art.isNull()) return;
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.setOpacity(opacity);
        p.drawPixmap(rect(), art);
    }
};

/* Left navigation sidebar wrapper: white panel + navigation list + archway watermark footer */
class CampusNavSidebar : public QFrame {
public:
    explicit CampusNavSidebar(QListWidget *navList, const QString &footerText,
                              int width = 186, QWidget *parent = nullptr)
        : QFrame(parent) {
        setObjectName("navPanel");
        setFixedWidth(width);
        setStyleSheet(
            "QFrame#navPanel { background:#ffffff; border:0; border-right:1px solid #dce6e1; }"
            "QFrame#navPanel QListWidget#navigation { background:transparent; border:0; border-right:0; padding:16px 10px 8px 10px; }"
        );
        auto v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 14);
        v->setSpacing(6);
        navList->setFixedWidth(width - 1);
        v->addWidget(navList, 1);

        auto sep = new QFrame;
        sep->setFixedHeight(1);
        sep->setStyleSheet("background:#e8efeb; border:0; margin:0 18px;");
        v->addWidget(sep);
        v->addSpacing(4);

        auto mark = new ArchwayMark(width - 28, 0.38);
        v->addWidget(mark, 0, Qt::AlignHCenter);

        if (!footerText.isEmpty()) {
            auto cap = new QLabel(footerText);
            cap->setAlignment(Qt::AlignCenter);
            cap->setStyleSheet("background:transparent; color:#728b82; font-size:7.5pt; letter-spacing:1.2px;");
            v->addWidget(cap);
        }
    }
};

/* Main content container with very faint bottom-right North Gate archway watermark */
class CampusContentPanel : public QWidget {
    QPixmap watermark;
public:
    explicit CampusContentPanel(QWidget *parent = nullptr) : QWidget(parent) {
        setObjectName("content");
        watermark.load(":/campus/archway_watermark.png");
    }
protected:
    void paintEvent(QPaintEvent *ev) override {
        QPainter p(this);
        p.fillRect(ev->rect(), QColor("#f4f7f5"));
        if (!watermark.isNull()) {
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            p.setOpacity(0.085);
            const int w = qBound(260, width() / 3, 440);
            const int h = w * watermark.height() / qMax(1, watermark.width());
            QRect dst(width() - w - 18, height() - h - 8, w, h);
            p.drawPixmap(dst, watermark);
        }
    }
};

/* Wide campus photography banner with restrained deep-green gradient scrim */
class CampusBanner : public QFrame {
    QPixmap photo;
    qreal fx = 0.5, fy = 0.46;
    qreal radius = 14.0;
    qreal scrimEnd = 0.14;
public:
    CampusBanner(const QString &photoPath, int fixedHeight,
                 qreal focusX = 0.5, qreal focusY = 0.46, qreal rightScrim = 0.14,
                 QWidget *parent = nullptr)
        : QFrame(parent), fx(focusX), fy(focusY), scrimEnd(rightScrim) {
        photo.load(photoPath);
        setFixedHeight(fixedHeight);
        setObjectName("campusBanner");
        setStyleSheet("QFrame#campusBanner { background:transparent; border:0; }"
                      "QFrame#campusBanner QLabel { background:transparent; }");
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath clip;
        clip.addRoundedRect(r, radius, radius);
        p.setClipPath(clip);

        p.fillRect(r, QColor("#103e36"));
        drawCoverImage(p, r, photo, fx, fy);

        QLinearGradient grad(r.left(), 0, r.right(), 0);
        grad.setColorAt(0.0,  QColor(11, 46, 39, 232));
        grad.setColorAt(0.42, QColor(15, 58, 49, 192));
        grad.setColorAt(0.72, QColor(16, 62, 54, 108));
        grad.setColorAt(1.0,  QColor(16, 62, 54, int(255 * scrimEnd)));
        p.fillRect(r, grad);

        QLinearGradient accent(r.left(), 0, r.left() + r.width() * 0.55, 0);
        accent.setColorAt(0.0, QColor(232, 198, 128, 195));
        accent.setColorAt(1.0, QColor(232, 198, 128, 0));
        p.fillRect(QRectF(r.left(), r.bottom() - 2.5, r.width() * 0.55, 2.5), accent);

        p.setClipping(false);
        p.setPen(QPen(QColor(16, 62, 54, 28), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, radius, radius);
    }
};

/* Edge-to-edge full-bleed Hero section matching Web index.html (with 3px gold bottom border) */
class CampusFullHero : public QFrame {
    QPixmap photo;
    qreal fx = 0.5, fy = 0.44;
    bool centeredScrim = true;
public:
    CampusFullHero(const QString &photoPath, int fixedHeight,
                   bool centered = true, qreal focusX = 0.5, qreal focusY = 0.44,
                   QWidget *parent = nullptr)
        : QFrame(parent), fx(focusX), fy(focusY), centeredScrim(centered) {
        photo.load(photoPath);
        setFixedHeight(fixedHeight);
        setObjectName("fullHero");
        setStyleSheet("QFrame#fullHero { background:transparent; border:0; }"
                      "QFrame#fullHero QLabel { background:transparent; }");
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QRectF r = rect();
        p.fillRect(r, QColor("#103e36"));
        drawCoverImage(p, r, photo, fx, fy);

        if (centeredScrim) {
            // Balanced atmospheric scrim keeping the building clearly visible while centered text pops
            QLinearGradient v(0, r.top(), 0, r.bottom());
            v.setColorAt(0.0,  QColor(10, 42, 36, 178));
            v.setColorAt(0.45, QColor(14, 54, 46, 152));
            v.setColorAt(1.0,  QColor(10, 38, 32, 206));
            p.fillRect(r, v);
        } else {
            QLinearGradient h(r.left(), 0, r.right(), 0);
            h.setColorAt(0.0,  QColor(10, 44, 37, 234));
            h.setColorAt(0.55, QColor(16, 62, 54, 196));
            h.setColorAt(1.0,  QColor(16, 62, 54, 118));
            p.fillRect(r, h);
        }

        // Crisp warm-gold bottom accent border matching Web hero
        p.fillRect(QRectF(r.left(), r.bottom() - 3.0, r.width(), 3.0), QColor("#e2bf79"));
    }
};

/* Deep-green footer matching Web footer with white-tinted North Gate archway watermark */
class CampusFooter : public QFrame {
    QPixmap archwayWhite;
public:
    explicit CampusFooter(QWidget *parent = nullptr) : QFrame(parent) {
        QImage img(":/campus/archway_watermark.png");
        if (!img.isNull()) {
            img = img.convertToFormat(QImage::Format_ARGB32);
            for (int y = 0; y < img.height(); ++y) {
                auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = 0; x < img.width(); ++x) {
                    int a = qAlpha(line[x]);
                    if (a > 0) line[x] = qRgba(255, 255, 255, a);
                }
            }
            archwayWhite = QPixmap::fromImage(img);
        }
        setFixedHeight(132);
        setStyleSheet("background:#103e36; border-top:2px solid rgba(226,191,121,110);");
        auto lay = new QHBoxLayout(this);
        lay->setContentsMargins(64, 24, 64, 22);
        auto left = new QVBoxLayout;
        left->setSpacing(6);
        left->addWidget(new CampusWordmark(true, 34));
        auto addr = new QLabel("中大图书馆 · SYSU LIBRARY　｜　广州市海珠区新港西路 135 号");
        addr->setStyleSheet("background:transparent; color:rgba(218,234,226,195); font-size:9pt;");
        left->addWidget(addr);
        lay->addLayout(left);
        lay->addStretch();
    }
protected:
    void paintEvent(QPaintEvent *ev) override {
        QFrame::paintEvent(ev);
        if (archwayWhite.isNull()) return;
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.setOpacity(0.13);
        const int w = qMin(340, width() / 3);
        const int h = w * archwayWhite.height() / qMax(1, archwayWhite.width());
        p.drawPixmap(QRect(width() - w - 32, height() - h + 4, w, h), archwayWhite);
    }
};

/* Featured recommendation card with softly blended library facade on right side */
class CampusFeatureCard : public QFrame {
    QPixmap photo;
public:
    explicit CampusFeatureCard(const QString &photoPath = ":/campus/img07.jpg", QWidget *parent = nullptr)
        : QFrame(parent) {
        photo.load(photoPath);
        setObjectName("feature");
        setStyleSheet("QFrame#feature { background:transparent; border:0; }"
                      "QFrame#feature QLabel { background:transparent; color:#ffffff; }"
                      "QFrame#feature QPushButton { background:#f6e2b4; color:#163f35; border:0; border-radius:8px; padding:7px 20px; min-height:20px; font-weight:bold; }"
                      "QFrame#feature QPushButton:hover { background:#ffecc5; }");
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath clip;
        clip.addRoundedRect(r, 12, 12);
        p.setClipPath(clip);

        p.fillRect(r, QColor("#103e36"));
        if (!photo.isNull()) {
            QRectF rightBand(r.left() + r.width() * 0.34, r.top(), r.width() * 0.66, r.height());
            drawCoverImage(p, rightBand, photo, 0.5, 0.42);
        }
        QLinearGradient grad(r.left(), 0, r.right(), 0);
        grad.setColorAt(0.0,  QColor(16, 62, 54, 255));
        grad.setColorAt(0.40, QColor(16, 62, 54, 248));
        grad.setColorAt(0.72, QColor(24, 82, 69, 198));
        grad.setColorAt(1.0,  QColor(24, 82, 69, 132));
        p.fillRect(r, grad);

        p.setClipping(false);
        p.setPen(QPen(QColor(255, 255, 255, 24), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 12, 12);
    }
};

/* Reader membership card with subtle red-brick arcade texture (img06) and official white crest */
class CampusReaderCard : public QFrame {
    QPixmap texture;
    QPixmap crest;
public:
    explicit CampusReaderCard(QWidget *parent = nullptr) : QFrame(parent) {
        texture.load(":/campus/img06.jpg");
        crest.load(":/campus/crest_white.png");
        setObjectName("readerCard");
        setStyleSheet("QFrame#readerCard { background:transparent; border:0; }");
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath clip;
        clip.addRoundedRect(r, 16, 16);
        p.setClipPath(clip);

        p.fillRect(r, QColor("#163832"));
        drawCoverImage(p, r, texture, 0.45, 0.50);

        QLinearGradient grad(0, r.top(), 0, r.bottom());
        grad.setColorAt(0.0,  QColor(22, 42, 43, 212));
        grad.setColorAt(0.52, QColor(14, 54, 46, 224));
        grad.setColorAt(1.0,  QColor(11, 44, 37, 242));
        p.fillRect(r, grad);

        if (!crest.isNull()) {
            p.save();
            p.setOpacity(0.14);
            const qreal s = 104.0;
            QRectF cRect(r.right() - s + 22, r.top() - 16, s, s);
            p.drawPixmap(cRect, crest, QRectF(crest.rect()));
            p.restore();
        }

        QLinearGradient bar(r.left(), 0, r.right(), 0);
        bar.setColorAt(0.0, QColor(226, 191, 121, 200));
        bar.setColorAt(1.0, QColor(226, 191, 121, 35));
        p.fillRect(QRectF(r.left(), r.bottom() - 3.0, r.width(), 3.0), bar);

        p.setClipping(false);
        p.setPen(QPen(QColor(255, 255, 255, 34), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 16, 16);
    }
};

/* Split poster photo column for the login dialog */
class LoginPoster : public QWidget {
    QPixmap photo;
    QString tagText, titleText, mottoText;
    qreal fx = 0.5, fy = 0.42;
public:
    LoginPoster(const QString &photoPath, QString tag, QString title, QString motto,
                qreal focusX = 0.5, qreal focusY = 0.42, QWidget *parent = nullptr)
        : QWidget(parent), tagText(std::move(tag)), titleText(std::move(title)),
          mottoText(std::move(motto)), fx(focusX), fy(focusY) {
        photo.load(photoPath);
        setFixedWidth(366);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
        QRectF r = rect();
        p.fillRect(r, QColor("#103e36"));
        drawCoverImage(p, r, photo, fx, fy);

        QLinearGradient grad(0, r.top(), 0, r.bottom());
        grad.setColorAt(0.0,  QColor(10, 40, 34, 175));
        grad.setColorAt(0.28, QColor(12, 48, 40, 36));
        grad.setColorAt(0.56, QColor(12, 48, 40, 92));
        grad.setColorAt(0.76, QColor(10, 40, 34, 214));
        grad.setColorAt(1.0,  QColor(9, 34, 28, 246));
        p.fillRect(r, grad);

        p.setPen(QColor(232, 242, 236, 230));
        QFont tagFont("Microsoft YaHei UI", 8);
        tagFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
        p.setFont(tagFont);
        p.drawText(QRectF(28, 26, r.width() - 56, 24), Qt::AlignLeft | Qt::AlignVCenter, tagText);

        p.fillRect(QRectF(28, r.bottom() - 108, 36, 2.5), QColor("#e2bf79"));

        p.setPen(Qt::white);
        QFont titleFont("SimSun", 22, QFont::Bold);
        titleFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
        p.setFont(titleFont);
        p.drawText(QRectF(28, r.bottom() - 98, r.width() - 56, 44), Qt::AlignLeft | Qt::AlignVCenter, titleText);

        p.setPen(QColor(220, 234, 227, 235));
        QFont mottoFont("Microsoft YaHei UI", 9);
        mottoFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.6);
        p.setFont(mottoFont);
        p.drawText(QRectF(28, r.bottom() - 52, r.width() - 56, 26), Qt::AlignLeft | Qt::AlignVCenter, mottoText);
    }
};

/* Right login form surface with faint bottom-right archway watermark */
class LoginFormPanel : public QWidget {
    QPixmap watermark;
public:
    explicit LoginFormPanel(QWidget *parent = nullptr) : QWidget(parent) {
        watermark.load(":/campus/archway_watermark.png");
    }
protected:
    void paintEvent(QPaintEvent *ev) override {
        QPainter p(this);
        p.fillRect(ev->rect(), QColor("#fafcfa"));
        if (!watermark.isNull()) {
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            p.setOpacity(0.14);
            const int w = qMin(width() - 36, 280);
            const int h = w * watermark.height() / qMax(1, watermark.width());
            p.drawPixmap(QRect(width() - w - 12, height() - h - 8, w, h), watermark);
        }
    }
};

/* Two-column campus-themed login dialog using official transparent green wordmark */
inline bool showLoginDialog(QWidget *parent,
                            const QString &windowTitle,
                            const QString &posterPhoto,
                            qreal focusX, qreal focusY,
                            const QString &posterTag,
                            const QString &posterTitle,
                            const QString &posterMotto,
                            const QString &headingText,
                            const QString &subtitleText,
                            const QString &userLabel,
                            const QString &userPlaceholder,
                            QString &outUser,
                            QString &outPassword,
                            QString *inOutServer = nullptr) {
    QDialog dialog(parent);
    dialog.setWindowTitle(windowTitle);
    dialog.setFixedSize(784, inOutServer ? 526 : 466);
    dialog.setModal(true);

    auto root = new QHBoxLayout(&dialog);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(new LoginPoster(posterPhoto, posterTag, posterTitle, posterMotto, focusX, focusY));

    auto right = new LoginFormPanel;
    auto col = new QVBoxLayout(right);
    col->setContentsMargins(42, 32, 42, 30);
    col->setSpacing(0);

    // Official green horizontal SYSU wordmark + crest
    col->addWidget(new CampusWordmark(false, 44));
    col->addSpacing(12);
    auto rule = new QFrame;
    rule->setFixedHeight(1);
    rule->setStyleSheet("background:#e0e9e4; border:0;");
    col->addWidget(rule);
    col->addSpacing(14);

    auto hLabel = new QLabel(headingText);
    hLabel->setStyleSheet("background:transparent; font:bold 15pt 'SimSun','宋体'; color:#123e33; letter-spacing:1.5px;");
    col->addWidget(hLabel);
    auto sLabel = new QLabel(subtitleText);
    sLabel->setStyleSheet("background:transparent; font-size:8.8pt; color:#5a756c;");
    col->addWidget(sLabel);

    col->addSpacing(22);

    auto userCaption = new QLabel(userLabel);
    userCaption->setStyleSheet("background:transparent; font-size:9pt; color:#33534a; font-weight:bold;");
    col->addWidget(userCaption);
    col->addSpacing(6);
    auto userEdit = new QLineEdit(outUser);
    userEdit->setPlaceholderText(userPlaceholder);
    userEdit->setMinimumHeight(40);
    userEdit->setStyleSheet(
        "QLineEdit { background:#ffffff; border:1px solid #d4e0da; border-radius:8px; padding:0 12px; color:#1d352f; font-size:10pt; }"
        "QLineEdit:focus { border:1.5px solid #116953; }"
    );
    col->addWidget(userEdit);

    col->addSpacing(14);

    auto pwdCaption = new QLabel("密码");
    pwdCaption->setStyleSheet("background:transparent; font-size:9pt; color:#33534a; font-weight:bold;");
    col->addWidget(pwdCaption);
    col->addSpacing(6);
    auto pwdEdit = new QLineEdit;
    pwdEdit->setEchoMode(QLineEdit::Password);
    pwdEdit->setPlaceholderText("请输入密码");
    pwdEdit->setMinimumHeight(40);
    pwdEdit->setStyleSheet(
        "QLineEdit { background:#ffffff; border:1px solid #d4e0da; border-radius:8px; padding:0 12px; color:#1d352f; font-size:10pt; }"
        "QLineEdit:focus { border:1.5px solid #116953; }"
    );
    col->addWidget(pwdEdit);

    QLineEdit *serverEdit = nullptr;
    if (inOutServer) {
        col->addSpacing(12);
        auto srvCaption = new QLabel("服务器地址（本机或局域网主机 IP）");
        srvCaption->setStyleSheet("background:transparent; font-size:8.8pt; color:#4b6860; font-weight:bold;");
        col->addWidget(srvCaption);
        col->addSpacing(5);
        serverEdit = new QLineEdit(inOutServer->trimmed().isEmpty() ? QStringLiteral("127.0.0.1:8765") : *inOutServer);
        serverEdit->setPlaceholderText("默认 127.0.0.1:8765，跨机联机填主机 IP");
        serverEdit->setMinimumHeight(36);
        serverEdit->setStyleSheet(
            "QLineEdit { background:#f7faf8; border:1px solid #d4e0da; border-radius:8px; padding:0 12px; color:#2b4740; font-size:9.5pt; }"
            "QLineEdit:focus { background:#ffffff; border:1.5px solid #116953; }"
        );
        col->addWidget(serverEdit);
        QObject::connect(serverEdit, &QLineEdit::returnPressed, &dialog, &QDialog::accept);
    }

    col->addSpacing(inOutServer ? 18 : 24);

    auto btns = new QHBoxLayout;
    btns->setSpacing(12);
    auto loginBtn = new QPushButton("登录");
    loginBtn->setMinimumHeight(42);
    loginBtn->setDefault(true);
    loginBtn->setCursor(Qt::PointingHandCursor);
    loginBtn->setStyleSheet(
        "QPushButton { background:#116953; color:#ffffff; border:0; border-radius:8px; font:bold 10.5pt 'Microsoft YaHei UI'; letter-spacing:2px; }"
        "QPushButton:hover { background:#1c8067; }"
        "QPushButton:pressed { background:#0d5241; }"
    );
    auto cancelBtn = new QPushButton("取消");
    cancelBtn->setMinimumHeight(42);
    cancelBtn->setFixedWidth(88);
    cancelBtn->setCursor(Qt::PointingHandCursor);
    cancelBtn->setStyleSheet(
        "QPushButton { background:#ffffff; color:#3e5c53; border:1px solid #d4e0da; border-radius:8px; font-size:10pt; }"
        "QPushButton:hover { background:#edf4f0; border-color:#adc4ba; }"
    );
    btns->addWidget(loginBtn, 1);
    btns->addWidget(cancelBtn);
    col->addLayout(btns);
    col->addStretch();

    QObject::connect(loginBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(userEdit, &QLineEdit::returnPressed, pwdEdit, qOverload<>(&QLineEdit::setFocus));
    QObject::connect(pwdEdit, &QLineEdit::returnPressed, &dialog, &QDialog::accept);

    root->addWidget(right, 1);
    userEdit->setFocus();

    if (dialog.exec() != QDialog::Accepted) return false;
    outUser = userEdit->text();
    outPassword = pwdEdit->text();
    if (inOutServer && serverEdit) *inOutServer = serverEdit->text().trimmed();
    return true;
}

} // namespace campus
