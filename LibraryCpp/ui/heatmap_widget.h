#pragma once
#include <QtWidgets>
#include <QPainterPath>

/* GitHub-inspired refined square-cell Weekday x Time-Slot Heatmap
 * - Locked square rounded cells (never stretched into flat bricks)
 * - Clean by default (no cluttered numbers inside cells)
 * - Warm-gold peak ring + smooth botanical emerald color ramp
 * - Hover highlights cell + weekday/slot axis labels + custom floating dark-green popover
 */
class HeatmapWidget : public QWidget {
    int grid[7][6] = {};
    int maxVal = 0;
    int totalVal = 0;
    int peakDay = -1, peakSlot = -1;
    int hoverDay = -1, hoverSlot = -1;

    const QStringList dayLabels = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
    const QStringList slotLabels = {"08–10", "10–12", "12–14", "14–16", "16–18", "18–22"};
    const QStringList slotFull = {"08:00–10:00", "10:00–12:00", "12:00–14:00",
                                  "14:00–16:00", "16:00–18:00", "18:00–22:00"};

    struct LayoutMetrics {
        qreal originX = 0;
        qreal originY = 0;
        qreal cell = 30;
        qreal gap = 7;
    };

    LayoutMetrics metrics() const {
        LayoutMetrics m;
        const qreal labelW = 46.0;
        const qreal headerH = 26.0;
        const qreal footerH = 30.0;
        const qreal padX = 12.0;
        const qreal availW = qMax(180.0, width() - labelW - padX * 2);
        const qreal availH = qMax(180.0, height() - headerH - footerH - 8.0);
        m.gap = 7.0;
        const qreal maxCellW = (availW - m.gap * 5.0) / 6.0;
        const qreal maxCellH = (availH - m.gap * 6.0) / 7.0;
        // Strict square cells, capped at 36px so it stays crisp and compact
        m.cell = qBound(18.0, qMin(maxCellW, maxCellH), 36.0);
        const qreal gridW = 6.0 * m.cell + 5.0 * m.gap;
        const qreal gridH = 7.0 * m.cell + 6.0 * m.gap;
        m.originX = qMax(labelW + 4.0, (width() - (labelW + gridW)) * 0.5 + labelW);
        m.originY = headerH + qMax(0.0, (availH - gridH) * 0.5);
        return m;
    }

    QRectF cellRect(const LayoutMetrics &m, int day, int slot) const {
        return QRectF(m.originX + slot * (m.cell + m.gap),
                      m.originY + day * (m.cell + m.gap),
                      m.cell, m.cell);
    }

    static QColor lerpColor(const QColor &a, const QColor &b, qreal t) {
        t = qBound(0.0, t, 1.0);
        return QColor::fromRgbF(
            a.redF() + (b.redF() - a.redF()) * t,
            a.greenF() + (b.greenF() - a.greenF()) * t,
            a.blueF() + (b.blueF() - a.blueF()) * t
        );
    }

    static QColor heatColor(int val, int maxV) {
        if (val <= 0 || maxV <= 0) return QColor("#eef4f1");
        const qreal t = qBound(0.0, qreal(val) / maxV, 1.0);
        // Smooth 4-stop SYSU botanical emerald gradient
        const QColor c1("#d3ece0");
        const QColor c2("#84ccb0");
        const QColor c3("#2f8e6f");
        const QColor c4("#103e36");
        if (t < 0.33) return lerpColor(c1, c2, t / 0.33);
        if (t < 0.68) return lerpColor(c2, c3, (t - 0.33) / 0.35);
        return lerpColor(c3, c4, (t - 0.68) / 0.32);
    }

public:
    explicit HeatmapWidget(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumSize(320, 310);
        setMouseTracking(true);
        setStyleSheet("background:transparent;");
    }

    void setData(const QJsonArray &matrix) {
        maxVal = 0;
        totalVal = 0;
        peakDay = -1;
        peakSlot = -1;
        for (int d = 0; d < 7; ++d) {
            auto row = d < matrix.size() ? matrix[d].toArray() : QJsonArray{};
            for (int s = 0; s < 6; ++s) {
                int v = s < row.size() ? row[s].toInt() : 0;
                grid[d][s] = v;
                totalVal += v;
                if (v > maxVal) {
                    maxVal = v;
                    peakDay = d;
                    peakSlot = s;
                }
            }
        }
        update();
    }

    QString insightText() const {
        if (totalVal <= 0 || peakDay < 0) return "暂无借阅分布数据";
        double pct = 100.0 * maxVal / qMax(1, totalVal);
        return QString("高峰时段：<b>%1 %2</b>（%3 次 · 占 %4%）　·　累计样本 <b>%5</b> 次")
            .arg(dayLabels[peakDay], slotFull[peakSlot])
            .arg(maxVal)
            .arg(pct, 0, 'f', 1)
            .arg(totalVal);
    }

    void setPreviewHover(int day, int slot) {
        hoverDay = day;
        hoverSlot = slot;
        update();
    }

protected:
    void mouseMoveEvent(QMouseEvent *ev) override {
        const auto m = metrics();
        int nd = -1, ns = -1;
        for (int d = 0; d < 7 && nd < 0; ++d) {
            for (int s = 0; s < 6; ++s) {
                if (cellRect(m, d, s).contains(ev->position())) {
                    nd = d;
                    ns = s;
                    break;
                }
            }
        }
        if (nd != hoverDay || ns != hoverSlot) {
            hoverDay = nd;
            hoverSlot = ns;
            setCursor(nd >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
    }

    void leaveEvent(QEvent *) override {
        if (hoverDay != -1 || hoverSlot != -1) {
            hoverDay = -1;
            hoverSlot = -1;
            setCursor(Qt::ArrowCursor);
            update();
        }
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        const auto m = metrics();
        const QFont baseFont("Microsoft YaHei UI", 8.5);
        QFont boldFont = baseFont;
        boldFont.setBold(true);

        // Column headers (time slots)
        for (int s = 0; s < 6; ++s) {
            QRectF r = cellRect(m, 0, s);
            bool active = (s == hoverSlot);
            p.setFont(active ? boldFont : baseFont);
            p.setPen(active ? QColor("#103e36") : QColor("#6b837b"));
            p.drawText(QRectF(r.left() - 6, m.originY - 24, r.width() + 12, 18),
                       Qt::AlignCenter, slotLabels[s]);
        }

        // Row headers (weekdays) & clean square cells
        for (int d = 0; d < 7; ++d) {
            QRectF r0 = cellRect(m, d, 0);
            bool rowActive = (d == hoverDay);
            p.setFont(rowActive ? boldFont : baseFont);
            p.setPen(rowActive ? QColor("#103e36") : QColor("#6b837b"));
            p.drawText(QRectF(m.originX - 44, r0.top(), 36, r0.height()),
                       Qt::AlignRight | Qt::AlignVCenter, dayLabels[d]);

            for (int s = 0; s < 6; ++s) {
                QRectF cr = cellRect(m, d, s);
                int v = grid[d][s];
                bool isHover = (d == hoverDay && s == hoverSlot);
                bool isPeak = (d == peakDay && s == peakSlot && maxVal > 0);

                QColor fill = heatColor(v, maxVal);
                if (isHover) {
                    // Subtle lift & crisp warm-gold outline
                    QRectF hr = cr.adjusted(-1.5, -1.5, 1.5, 1.5);
                    p.setPen(QPen(QColor("#d9a94e"), 2.0));
                    p.setBrush(fill);
                    p.drawRoundedRect(hr, 7, 7);
                } else if (isPeak) {
                    p.setPen(QPen(QColor("#e2bf79"), 1.6));
                    p.setBrush(fill);
                    p.drawRoundedRect(cr, 6, 6);
                } else {
                    p.setPen(QPen(QColor(16, 62, 54, v > 0 ? 22 : 16), 1.0));
                    p.setBrush(fill);
                    p.drawRoundedRect(cr, 6, 6);
                }
            }
        }

        // Legend aligned neatly with the right edge of the square grid
        const qreal gridRight = m.originX + 6.0 * m.cell + 5.0 * m.gap;
        const qreal legY = m.originY + 7.0 * m.cell + 6.0 * m.gap + 12.0;
        const QList<QColor> stops = {
            QColor("#eef4f1"), QColor("#d3ece0"), QColor("#84ccb0"),
            QColor("#2f8e6f"), QColor("#103e36")
        };
        p.setFont(QFont("Microsoft YaHei UI", 8));
        p.setPen(QColor("#789088"));
        qreal x = gridRight - 16.0;
        p.drawText(QRectF(x, legY - 2, 18, 16), Qt::AlignRight | Qt::AlignVCenter, "多");
        for (int i = stops.size() - 1; i >= 0; --i) {
            x -= 16.0;
            p.setPen(QPen(QColor(16, 62, 54, 24), 0.8));
            p.setBrush(stops[i]);
            p.drawRoundedRect(QRectF(x, legY, 12, 12), 3, 3);
        }
        p.setPen(QColor("#789088"));
        p.drawText(QRectF(x - 22, legY - 2, 18, 16), Qt::AlignRight | Qt::AlignVCenter, "少");

        // Peak legend note on the left of legend row
        if (maxVal > 0) {
            p.setPen(QPen(QColor("#e2bf79"), 1.5));
            p.setBrush(QColor("#103e36"));
            p.drawRoundedRect(QRectF(m.originX, legY, 12, 12), 3, 3);
            p.setPen(QColor("#6b837b"));
            p.drawText(QRectF(m.originX + 18, legY - 2, 90, 16), Qt::AlignLeft | Qt::AlignVCenter, "全周峰值");
        }

        // Custom floating dark-green popover tooltip on hover
        if (hoverDay >= 0 && hoverSlot >= 0) {
            QRectF target = cellRect(m, hoverDay, hoverSlot);
            int v = grid[hoverDay][hoverSlot];
            double pct = totalVal > 0 ? (100.0 * v / totalVal) : 0.0;
            QString line1 = QString("%1 · %2").arg(dayLabels[hoverDay], slotFull[hoverSlot]);
            QString line2 = QString("%1 次借阅（占 %2%）").arg(v).arg(pct, 0, 'f', 1);

            const qreal tipW = 166.0, tipH = 48.0;
            qreal tx = target.center().x() - tipW * 0.5;
            qreal ty = target.top() - tipH - 10.0;
            if (ty < 4.0) ty = target.bottom() + 10.0;
            const qreal maxTx = qMax(6.0, width() - tipW - 6.0);
            tx = qBound(6.0, tx, maxTx);
            QRectF tipRect(tx, ty, tipW, tipH);

            // Soft drop shadow
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(10, 38, 32, 38));
            p.drawRoundedRect(tipRect.translated(0, 3), 9, 9);

            // Deep SYSU green pill card
            p.setBrush(QColor("#103e36"));
            p.setPen(QPen(QColor("#e2bf79"), 1.0));
            p.drawRoundedRect(tipRect, 8, 8);

            QFont tf1("Microsoft YaHei UI", 8.2, QFont::Bold);
            p.setFont(tf1);
            p.setPen(QColor("#f6e2b4"));
            p.drawText(QRectF(tipRect.left() + 12, tipRect.top() + 6, tipW - 24, 17),
                       Qt::AlignLeft | Qt::AlignVCenter, line1);

            QFont tf2("Microsoft YaHei UI", 8.5);
            p.setFont(tf2);
            p.setPen(Qt::white);
            p.drawText(QRectF(tipRect.left() + 12, tipRect.top() + 24, tipW - 24, 18),
                       Qt::AlignLeft | Qt::AlignVCenter, line2);
        }
    }
};
