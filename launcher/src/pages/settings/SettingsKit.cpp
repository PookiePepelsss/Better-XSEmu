#include "SettingsKit.h"

#include "widgets/Icon.h"
#include "widgets/InfoNote.h"
#include "widgets/Motion.h"
#include "widgets/Shell.h"
#include "widgets/Text.h"

#include <QFocusEvent>
#include <QAbstractItemView>
#include <QDir>
#include <QEvent>
#include <QHash>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QListView>
#include <QPropertyAnimation>
#include <QRegion>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace SettingsKit {

QString notInBuild()
{
    return QStringLiteral("Not in this build yet.");
}

Row::Row(const QString& label, const QString& help, QWidget* parent)
    : QWidget(parent)
    , m_row(new QHBoxLayout(this))
    // (the row is their parent from the start: shown while parentless – `setVisible` below runs
    // before the layout reaches the row – each was a window of its own, flashing at startup)
    , m_help(new Label(help, Label::Style::Small, Theme::Role::Text2, this))
    , m_why(new Label({}, Label::Style::Caption, Theme::Role::Text3, this))
{
    m_row->setContentsMargins(20, 16, 20, 16);
    m_row->setSpacing(24);
    auto* text = new QVBoxLayout;
    text->setSpacing(4);
    auto* title = new Label(label, Label::Style::BodyMedium);
    title->setWordWrap(true);
    text->addWidget(title);
    m_help->setWordWrap(true);
    m_help->setVisible(!help.isEmpty());
    text->addWidget(m_help);
    m_why->setWordWrap(true);
    m_why->hide();
    text->addWidget(m_why);
    m_row->addLayout(text, 1);
}

void Row::addControl(QWidget* w)
{
    m_row->addWidget(w, 0, Qt::AlignVCenter);
}

void Row::setHelp(const QString& help)
{
    m_help->setText(help);
    m_help->setVisible(!help.isEmpty());
}

void Row::setUnavailable(const QString& why)
{
    for (int i = 1; i < m_row->count(); ++i) {
        if (QWidget* w = m_row->itemAt(i)->widget())
            w->setEnabled(false);
    }
    m_why->setText(why);
    m_why->show();
}

void Row::setAvailable()
{
    for (int i = 1; i < m_row->count(); ++i) {
        if (QWidget* w = m_row->itemAt(i)->widget())
            w->setEnabled(true);
    }
    m_why->hide();
}

void Row::setBorder(bool on)
{
    m_border = on;
    update();
}

void Row::paintEvent(QPaintEvent*)
{
    // a hairline above every row but the first in its panel
    QLayout* l = parentWidget() ? parentWidget()->layout() : nullptr;
    if (!m_border || !l || l->indexOf(this) <= 0)
        return;
    QPainter p(this);
    p.fillRect(QRect(0, 0, width(), 1), Theme::color(Theme::Role::Divider));
}

namespace {

// Anything that is not a row, padded like one and ruled off from the row above it.
class Block : public QWidget {
public:
    explicit Block(QWidget* w, int spacingBefore)
    {
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(20, 14 + spacingBefore / 2, 20, 16);
        v->addWidget(w);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QLayout* l = parentWidget() ? parentWidget()->layout() : nullptr;
        if (!l || l->indexOf(this) <= 0)
            return;
        QPainter p(this);
        p.fillRect(QRect(0, 0, width(), 1), Theme::color(Theme::Role::Divider));
    }
};

}

void Section::caps(const QString& text) const
{
    auto* shell = new Shell(text);
    body->addWidget(shell);
    *group = shell->body();
}

QVBoxLayout* Section::panel() const
{
    if (!*group) {
        auto* shell = new Shell;
        shell->setHeaderVisible(false);
        body->addWidget(shell);
        *group = shell->body();
    }
    return *group;
}

Row* Section::row(const QString& label, const QString& help, QWidget* control) const
{
    auto* r = new Row(label, help);
    if (control)
        r->addControl(control);
    panel()->addWidget(r);
    return r;
}

void Section::add(QWidget* w, int spacingBefore) const
{
    if (auto* note = qobject_cast<InfoNote*>(w); note && *group) {
        // a group's note reads as the shell's footer
        auto* shell = qobject_cast<Shell*>((*group)->parentWidget()->parentWidget());
        note->setPlain(true);
        shell->layout()->addWidget(note);
        return;
    }
    panel()->addWidget(new Block(w, spacingBefore));
}

void Section::finish() const
{
    body->addStretch(1);
}

QString sectionIcon(const QString& title)
{
    static const QHash<QString, QString> icons{
        {QStringLiteral("Console"), QStringLiteral("gamepad")},     {QStringLiteral("Network"), QStringLiteral("network-off")},
        {QStringLiteral("Shaders"), QStringLiteral("bolt")},        {QStringLiteral("Run profile"), QStringLiteral("chip")},
        {QStringLiteral("Overlay"), QStringLiteral("overlay")},     {QStringLiteral("Game folders"), QStringLiteral("folder")},
        {QStringLiteral("Input"), QStringLiteral("keyboard")},      {QStringLiteral("Graphics"), QStringLiteral("monitor")},
        {QStringLiteral("Logs & crash reports"), QStringLiteral("file")}, {QStringLiteral("Updates"), QStringLiteral("refresh")},
        {QStringLiteral("About"), QStringLiteral("info")},
    };
    return icons.value(title);
}

namespace {

// The section's glyph on a raised 40 px tile, beside its title.
class HeadingTile : public QWidget {
public:
    explicit HeadingTile(QString icon)
        : m_icon(std::move(icon))
    {
        setFixedSize(40, 40);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const Palette& c = Theme::instance().palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c.borderStrong, 1));
        p.setBrush(c.raised);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 11, 11);
        Icon::paint(p, QRectF(rect()), m_icon, c.text, 20);
    }

private:
    QString m_icon;
};

}

Section makeSection(const QString& title, const QString& description)
{
    auto* page = new QWidget;
    auto* centre = new QHBoxLayout(page);
    centre->setContentsMargins(Metrics::PagePadding, Metrics::S12, Metrics::PagePadding, 64);
    auto* column = new QWidget;
    column->setMaximumWidth(760);
    column->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    centre->addStretch(1);
    centre->addWidget(column, 1000);
    centre->addStretch(1);
    auto* v = new QVBoxLayout(column);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(Metrics::S6);
    auto** group = new QVBoxLayout*(nullptr);
    QObject::connect(page, &QObject::destroyed, [group] { delete group; });
    if (title.isEmpty())
        return {page, v, group};
    auto* head = new QHBoxLayout;
    head->setContentsMargins(0, 0, 0, Metrics::S4);
    head->setSpacing(16);
    if (const QString icon = sectionIcon(title); !icon.isEmpty())
        head->addWidget(new HeadingTile(icon), 0, Qt::AlignTop);
    auto* text = new QVBoxLayout;
    text->setSpacing(4);
    text->addWidget(new Label(title, Label::Style::SectionTitle));
    auto* d = new Label(description, Label::Style::Small, Theme::Role::Text2);
    d->setWordWrap(true);
    text->addWidget(d);
    head->addLayout(text, 1);
    v->addLayout(head);
    return {page, v, group};
}

namespace {

// A dropdown open: its button and its list are one shape, rounded like the buttons on the outside and
// square where the two meet. `squareTop`: the side of `box` that meets the other part.
QPainterPath joinedShape(const QRectF& box, bool squareTop)
{
    const qreal r = Metrics::RadiusLg;
    QPainterPath shape;
    shape.setFillRule(Qt::WindingFill); // the square half adds to the round shape, not cuts it
    shape.addRoundedRect(box, r, r);
    shape.addRect(squareTop ? box.adjusted(0, 0, 0, -box.height() / 2) : box.adjusted(0, box.height() / 2, 0, 0));
    return shape.simplified();
}

// The edge of that shape, open on the joining side: down one side, round the far corners, up the
// other (a simplified outline kept a stray line where the square half met the round one).
QPainterPath joinedEdge(const QRectF& box, bool squareTop)
{
    const qreal r = Metrics::RadiusLg;
    const qreal d = 2 * r;
    QPainterPath edge;
    if (squareTop) {
        edge.moveTo(box.left(), box.top());
        edge.lineTo(box.left(), box.bottom() - r);
        edge.arcTo(QRectF(box.left(), box.bottom() - d, d, d), 180, 90);
        edge.lineTo(box.right() - r, box.bottom());
        edge.arcTo(QRectF(box.right() - d, box.bottom() - d, d, d), 270, 90);
        edge.lineTo(box.right(), box.top());
    } else {
        edge.moveTo(box.left(), box.bottom());
        edge.lineTo(box.left(), box.top() + r);
        edge.arcTo(QRectF(box.left(), box.top(), d, d), 180, -90);
        edge.lineTo(box.right() - r, box.top());
        edge.arcTo(QRectF(box.right() - d, box.top(), d, d), 90, -90);
        edge.lineTo(box.right(), box.bottom());
    }
    return edge;
}

// The edge round a dropdown's open list, over the list and letting clicks through: no line where it
// meets the button, which draws its own part of the same edge.
class DropEdge : public QWidget {
public:
    DropEdge(QWidget* list, bool squareTop)
        : QWidget(list)
        , m_squareTop(squareTop)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }
    void setSquareTop(bool on) { m_squareTop = on; update(); }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Theme::instance().palette().borderStrong, 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(joinedEdge(QRectF(rect()).adjusted(0.5, 0, -0.5, 0).adjusted(0, m_squareTop ? 0 : 0.5, 0, m_squareTop ? -0.5 : 0), m_squareTop));
    }

private:
    bool m_squareTop;
};

}

void Dropdown::paintEvent(QPaintEvent*)
{
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
        p.setOpacity(Metrics::DisabledOpacity);
    const bool hover = underMouse() && isEnabled();
    // a filled button: brighter under the mouse; opening it changes nothing, the list takes its colour
    p.setPen(Qt::NoPen);
    p.setBrush(fill());
    // one shape with the list while open: square where the list meets it, round on the far side
    if (m_open)
        p.drawPath(joinedShape(QRectF(rect()), m_above));
    else
        p.drawRoundedRect(QRectF(rect()), Metrics::RadiusLg, Metrics::RadiusLg);
    // a thin edge, as a secondary button has: a touch stronger under the mouse; open, it runs on round
    // the list and leaves the side the two share open
    p.save();
    p.setPen(QPen(m_open ? c.borderStrong : Motion::mix(c.borderStrong, c.text3, 0.35 * (isEnabled() ? m_hoverT->value() : 0)), 1));
    p.setBrush(Qt::NoBrush);
    const QRectF edge = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (m_open) {
        // open toward the list: the far side and both sides, nothing along the join
        p.drawPath(joinedEdge(QRectF(rect()).adjusted(0.5, m_above ? 0 : 0.5, -0.5, m_above ? -0.5 : 0), m_above));
    } else {
        p.drawRoundedRect(edge, Metrics::RadiusLg, Metrics::RadiusLg);
    }
    p.restore();
    p.setFont(Theme::font(13));
    p.setPen(c.text);
    QRect text = rect().adjusted(12, 0, -30, 0);
    if (const QIcon icon = itemIcon(currentIndex()); !icon.isNull()) {
        const QSize s = iconSize();
        icon.paint(&p, QRect(QPoint(text.left(), (height() - s.height()) / 2), s));
        text.setLeft(text.left() + s.width() + 8);
    }
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(p.font()).elidedText(currentText(), Qt::ElideRight, text.width()));
    const QRectF chevron(width() - 24, (height() - 12) / 2.0, 12, 12);
    if (m_open) {
        // pointing up while the list is open
        p.translate(chevron.center());
        p.rotate(180);
        p.translate(-chevron.center());
    }
    Icon::paint(p, chevron, QStringLiteral("chevron-down"), m_open || hover ? c.text : c.text2, 12);
}

QColor Dropdown::fill() const
{
    const Palette& c = Theme::instance().palette();
    return Motion::mix(c.well, c.raised, isEnabled() ? m_hoverT->value() : 0);
}

bool Dropdown::event(QEvent* e)
{
    if (e->type() == QEvent::Enter)
        m_hoverT->to(1);
    else if (e->type() == QEvent::Leave && !m_open) // the pointer going to the open list keeps the button's colour
        m_hoverT->to(0);
    return QComboBox::event(e);
}

void Dropdown::showPopup()
{
    // the list holds the other choices only: the one picked is on the button already
    if (count() <= 1)
        return;
    if (auto* rows = qobject_cast<QListView*>(view()))
        rows->setRowHidden(currentIndex(), true);
    m_open = true;
    QComboBox::showPopup();
    // flush against the button and as wide as it (Qt leaves a gap and sizes it to its items)
    if (QWidget* list = view()->window(); list != window()) {
        const QPoint below = mapToGlobal(QPoint(0, height()));
        m_above = list->y() < mapToGlobal(QPoint(0, 0)).y();
        const int w = qMax(width(), list->width());
        list->setGeometry(below.x(), m_above ? mapToGlobal(QPoint(0, 0)).y() - list->height() : below.y(), w, list->height());
        // rounded like the buttons on its far side, square where it meets the button, and edged
        list->setMask(QRegion(joinedShape(QRectF(0, 0, w, list->height()), !m_above).toFillPolygon().toPolygon()));
        auto* edge = static_cast<DropEdge*>(list->findChild<QWidget*>(QStringLiteral("dropEdge"), Qt::FindDirectChildrenOnly));
        if (!edge) {
            edge = new DropEdge(list, !m_above);
            edge->setObjectName(QStringLiteral("dropEdge"));
        }
        edge->setSquareTop(!m_above);
        // the list in the button's own colour, so opening it changes no colour
        const QString bg = QStringLiteral("background: %1;").arg(fill().name(QColor::HexArgb));
        list->setStyleSheet(bg);
        view()->setStyleSheet(QStringLiteral("QAbstractItemView { %1 }").arg(bg));
        edge->setGeometry(0, 0, w, list->height());
        edge->raise();
        edge->show();
        // fades in, as the launcher's other panels do
        if (!Motion::reduced()) {
            auto* fade = new QPropertyAnimation(list, "windowOpacity", list);
            fade->setDuration(Motion::Fast);
            fade->setEasingCurve(QEasingCurve::OutCubic);
            fade->setStartValue(0.0);
            fade->setEndValue(1.0);
            fade->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }
    update();
}

void Dropdown::hidePopup()
{
    QComboBox::hidePopup();
    if (auto* rows = qobject_cast<QListView*>(view())) {
        for (int row = 0; row < count(); ++row)
            rows->setRowHidden(row, false);
    }
    m_open = false;
    m_hoverT->to(underMouse() ? 1 : 0);
    update();
}

QComboBox* dropdown(const QList<QPair<QString, QVariant>>& items, const QVariant& current, int width)
{
    auto* c = new Dropdown;
    // Fusion gives a combo's list QComboMenuDelegate, which draws menu items itself: a frame round
    // the current one, none of the sheet's item rules. The standard delegate follows the sheet.
    c->setItemDelegate(new QStyledItemDelegate(c));
    for (const auto& it : items)
        c->addItem(it.first, it.second);
    const int i = c->findData(current);
    c->setCurrentIndex(i >= 0 ? i : 0);
    c->setFixedSize(width, 32);
    c->setCursor(Qt::PointingHandCursor);
    return c;
}

Label* status(const QString& text, Theme::Role role)
{
    auto* l = new Label(text, Label::Style::SmallMedium, role);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

namespace {

class KeyCap : public QWidget {
public:
    explicit KeyCap(QString key)
        : m_key(std::move(key))
    {
        const QFontMetrics fm(Theme::mono(11));
        setFixedSize(fm.horizontalAdvance(m_key) + 16, 24);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -1.5);
        p.setPen(QPen(Theme::color(Theme::Role::BorderStrong), 1));
        p.setBrush(Theme::color(Theme::Role::Raised));
        p.drawRoundedRect(r.translated(0, 1), 6, 6);
        p.drawRoundedRect(r, 6, 6);
        p.setFont(Theme::mono(11));
        p.setPen(Theme::color(Theme::Role::Text));
        p.drawText(r, Qt::AlignCenter, m_key);
    }

private:
    QString m_key;
};

}

namespace {

class ShowWatcher : public QObject {
public:
    ShowWatcher(QWidget* w, std::function<void()> f)
        : QObject(w)
        , m_f(std::move(f))
    {
        w->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject*, QEvent* e) override
    {
        if (e->type() == QEvent::Show)
            m_f();
        return false;
    }

private:
    std::function<void()> m_f;
};

}

void onShow(QWidget* w, std::function<void()> f)
{
    new ShowWatcher(w, std::move(f));
}

QWidget* keyCap(const QString& key)
{
    return new KeyCap(key);
}

PathField::PathField(const QString& path, QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(32);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setPath(path);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PathField::setPath(const QString& path)
{
    m_path = QDir::toNativeSeparators(path);
    setToolTip(m_path);
    update();
}

void PathField::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    p.fillPath(path, Theme::color(Theme::Role::Hover));
    p.setPen(QPen(Theme::color(Theme::Role::Border), 1));
    p.drawPath(path);
    p.setFont(Theme::mono(12));
    p.setPen(Theme::color(Theme::Role::Text));
    const QRect text = rect().adjusted(12, 0, -12, 0);
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(p.font()).elidedText(m_path, Qt::ElideMiddle, text.width()));
}

}
