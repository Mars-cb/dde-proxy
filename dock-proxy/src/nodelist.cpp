#include "nodelist.h"
#include <QPainter>
#include <QResizeEvent>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QMouseEvent>

namespace Party {
namespace {
QString delayText(const QModelIndex &index)
{
    if (index.data(NodeTestingRole).toBool()) return QObject::tr("测速中");
    const int delay = index.data(NodeDelayRole).toInt();
    const auto error = index.data(NodeTestErrorRole).toString();
    if (delay < 0) return QObject::tr("未测速");
    if (delay > 0) return QString::number(delay) + " ms";
    return error.isEmpty() || error.contains("timeout", Qt::CaseInsensitive) || error.contains("deadline", Qt::CaseInsensitive)
        ? QObject::tr("超时") : QObject::tr("失败");
}
QRect statusRect(const QRect &itemRect, const QFont &font, const QModelIndex &index)
{
    const auto card = itemRect.adjusted(4, 4, -4, -4);
    const int width = qMin(card.width() - 24, qMax(56, QFontMetrics(font).horizontalAdvance(delayText(index)) + 12));
    return QRect(card.right() - 11 - width, card.top() + 23, width, 21);
}
class NodeDelegate : public QStyledItemDelegate {
public:
    explicit NodeDelegate(QObject *parent) : QStyledItemDelegate(parent) {}
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect card = option.rect.adjusted(4, 4, -4, -4);
        const auto &palette = option.palette;
        const bool active = index.data(NodeActiveRole).toBool();
        const bool testing = index.data(NodeTestingRole).toBool();
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = option.state & QStyle::State_MouseOver;
        const auto *list = qobject_cast<NodeList *>(parent());
        const bool delayHover = list && list->delayHovered(index) && (option.state & QStyle::State_Enabled);
        QColor background = palette.color(QPalette::WindowText);
        background.setAlpha(14);
        QColor border = palette.color(QPalette::WindowText);
        border.setAlpha(28);
        if (active || selected || hover) {
            QColor accent = palette.color(QPalette::Highlight);
            background = accent;
            background.setAlpha(active ? 36 : (selected ? 25 : 16));
            if (active || selected) border = accent;
        }
        painter->setPen(QPen(border, active ? 1.8 : 1));
        painter->setBrush(background);
        painter->drawRoundedRect(card, 8, 8);
        const int left = card.left() + 12;
        const int top = card.top() + 3;
        qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).paint(painter, QRect(left, top, 22, 16));
        auto font = option.font;
        if (font.pointSizeF() > 0) font.setPointSizeF(qMax(8.0, font.pointSizeF() - 1.5));
        font.setBold(active);
        painter->setFont(font);
        painter->setPen(palette.color(QPalette::Text));
        const QRect title(left + 30, top, card.width() - 56 - (active || testing ? 16 : 0), 18);
        painter->drawText(title, Qt::AlignLeft | Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(index.data(NodeDisplayNameRole).toString(), Qt::ElideRight, title.width()));
        if (testing) {
            const QRectF circle(card.right() - 26, top + 3, 14, 14);
            auto color = palette.color(QPalette::Highlight);
            color.setAlpha(45);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(color, 2));
            painter->drawEllipse(circle);
            painter->setPen(QPen(palette.color(QPalette::Highlight), 2, Qt::SolidLine, Qt::RoundCap));
            painter->drawArc(circle, (90 - parent()->property("node-spinner-angle").toInt()) * 16, -260 * 16);
        } else if (active) {
            painter->setPen(QPen(palette.color(QPalette::Highlight), 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const int x = card.right() - 21, y = top + 10;
            painter->drawLine(x - 4, y, x - 1, y + 3);
            painter->drawLine(x - 1, y + 3, x + 5, y - 4);
        }
        font.setBold(false);
        painter->setFont(font);
        QColor secondary = palette.color(QPalette::Text);
        secondary.setAlpha(150);
        painter->setPen(secondary);
        const QRect detail(left, top + 20, card.width() - 24, 17);
        const int delay = index.data(NodeDelayRole).toInt();
        const auto text = delayText(index);
        const int delayWidth = statusRect(option.rect, font, index).width();
        painter->drawText(detail.adjusted(0, 0, -delayWidth, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(index.data(NodeTypeRole).toString(), Qt::ElideRight, detail.width() - delayWidth));
        if (testing || delayHover) painter->setPen(palette.color(QPalette::Highlight));
        else if (delay >= 0) painter->setPen(delay == 0 || delay > 500 ? QColor("#de645b") : (delay > 200 ? QColor("#c18725") : QColor("#21a675")));
        if (delayHover && !testing) { font.setUnderline(true); painter->setFont(font); }
        painter->drawText(detail, Qt::AlignRight | Qt::AlignVCenter, text);
        if ((option.state & QStyle::State_HasFocus) && selected) {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(palette.color(QPalette::Highlight), 1, Qt::DotLine));
            painter->drawRoundedRect(card.adjusted(3, 3, -3, -3), 6, 6);
        }
        painter->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        const auto *view = qobject_cast<QListView *>(parent());
        return view ? QSize(qMax(1, view->gridSize().width() - 1), NodeCardHeight) : QSize(220, NodeCardHeight);
    }
};
}
NodeList::NodeList(QWidget *parent) : QListWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAutoFillBackground(false);
    viewport()->setAttribute(Qt::WA_TranslucentBackground);
    viewport()->setAutoFillBackground(false);
    setStyleSheet(QStringLiteral("QListWidget, QListWidget::item, QListWidget::item:selected, QListWidget::item:hover { background: transparent; border: none; } QScrollBar:vertical { background: transparent; width: 2px; } QScrollBar::handle:vertical { background: palette(mid); border-radius: 1px; min-height: 24px; } QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; border: none; background: transparent; } QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"));
    setViewMode(QListView::IconMode);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setMouseTracking(true);
    viewport()->setCursor(Qt::PointingHandCursor);
    setUniformItemSizes(false);
    setSpacing(0);
    setIconSize(QSize(28, 21));
    setItemDelegate(new NodeDelegate(this));
    setGridSize(QSize(220, NodeCardHeight));
    setProperty("node-spinner-angle", 0);
    m_animation.setInterval(40);
    connect(&m_animation, &QTimer::timeout, this, [this] {
        setProperty("node-spinner-angle", (property("node-spinner-angle").toInt() + 18) % 360);
        for (int row = 0; row < count(); ++row)
            if (item(row)->data(NodeTestingRole).toBool()) viewport()->update(visualItemRect(item(row)));
    });
}
void NodeList::syncAnimation()
{
    bool testing = false;
    for (int row = 0; row < count(); ++row) if (item(row)->data(NodeTestingRole).toBool()) { testing = true; break; }
    if (testing && isVisible()) { if (!m_animation.isActive()) m_animation.start(); }
    else m_animation.stop();
}
void NodeList::showEvent(QShowEvent *event) { QListWidget::showEvent(event); syncAnimation(); }
void NodeList::hideEvent(QHideEvent *event) { m_animation.stop(); QListWidget::hideEvent(event); }
QRect NodeList::delayRect(const QListWidgetItem *item) const
{
    if (!item) return {};
    auto font = item->font(); if (font.pointSizeF() > 0) font.setPointSizeF(qMax(8.0, font.pointSizeF() - 1.5)); font.setBold(false);
    return statusRect(visualItemRect(item), font, indexFromItem(item));
}
void NodeList::updateDelayHover(const QPoint &position)
{
    const auto *item = itemAt(position);
    const QModelIndex hovered = item && delayRect(item).contains(position) ? indexFromItem(item) : QModelIndex();
    if (hovered == m_hoveredDelay) return;
    const auto previous = m_hoveredDelay; m_hoveredDelay = hovered;
    if (previous.isValid()) viewport()->update(visualRect(previous));
    if (hovered.isValid()) viewport()->update(visualRect(hovered));
}
void NodeList::mouseMoveEvent(QMouseEvent *event)
{
    QListWidget::mouseMoveEvent(event);
    updateDelayHover(event->pos());
}
void NodeList::leaveEvent(QEvent *event)
{
    updateDelayHover(QPoint(-1, -1));
    QListWidget::leaveEvent(event);
}
void NodeList::mousePressEvent(QMouseEvent *event)
{
    m_delayGesture = false; m_suppressRelease = false;
    m_pressedDelay = QPersistentModelIndex();
    if (event->button() == Qt::LeftButton) {
        const auto *item = itemAt(event->pos());
        if (item && delayRect(item).contains(event->pos())) {
            m_delayGesture = true; m_pressedDelay = indexFromItem(item); event->accept(); return;
        }
    }
    QListWidget::mousePressEvent(event);
}
void NodeList::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_suppressRelease) { m_suppressRelease = false; event->accept(); return; }
    if (m_delayGesture) {
        m_delayGesture = false;
        const auto pressed = m_pressedDelay;
        m_pressedDelay = QPersistentModelIndex();
        const auto *item = itemAt(event->pos());
        if (pressed.isValid() && event->button() == Qt::LeftButton && item && indexFromItem(item) == pressed && delayRect(item).contains(event->pos()))
            emit delayClicked(item->data(Qt::UserRole).toString());
        event->accept(); return;
    }
    QListWidget::mouseReleaseEvent(event);
}
void NodeList::mouseDoubleClickEvent(QMouseEvent *event)
{
    const auto *item = itemAt(event->pos());
    if (event->button() == Qt::LeftButton && item && delayRect(item).contains(event->pos())) { m_suppressRelease = true; event->accept(); return; }
    QListWidget::mouseDoubleClickEvent(event);
}
void NodeList::resizeEvent(QResizeEvent *event)
{
    QListWidget::resizeEvent(event);
    // Use the actual viewport after the 2px scrollbar is laid out.
    const int width = qMax(1, viewport()->width() - 2);
    const int columns = qMax(1, width / 200);
    const QSize grid(width / columns, NodeCardHeight);
    if (grid != gridSize()) {
        setGridSize(grid);
        doItemsLayout();
    }
}
}
