#include "SmoothScroll.h"

#include "Motion.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QElapsedTimer>
#include <QTimer>

#include <cmath>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>

namespace {

constexpr int StepPx = 110; // per notch

// Follows a target per frame: each tick covers a fixed share of what is left, so a notch that lands
// near the end of a glide continues it at the speed it had instead of jumping to the new end (the
// old end-moving ease did that on slow scrolls) or restarting it at full speed (a fast spin's jerks).
class Glide : public QObject {
public:
    explicit Glide(QScrollBar* bar)
        : QObject(bar)
        , m_bar(bar)
    {
        setObjectName(QStringLiteral("smoothScroll"));
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(8);
        connect(&m_timer, &QTimer::timeout, this, &Glide::tick);
        // the user taking the bar (a drag, a click on the track, a key) ends the glide
        connect(bar, &QAbstractSlider::actionTriggered, this, [this] { m_timer.stop(); });
    }

    void by(double px)
    {
        if (!m_timer.isActive()) {
            m_pos = m_bar->value();
            m_target = m_pos;
            m_clock.start();
        }
        m_target = qBound(double(m_bar->minimum()), m_target + px, double(m_bar->maximum()));
        if (!m_timer.isActive() && qAbs(m_target - m_pos) >= 0.5)
            m_timer.start();
    }

private:
    void tick()
    {
        // frame-rate independent: 1 - e^(-dt/tau), tau 55 ms (about 250 ms to settle)
        const double dt = qMax<qint64>(1, m_clock.restart());
        m_pos += (m_target - m_pos) * (1.0 - std::exp(-dt / 55.0));
        if (qAbs(m_target - m_pos) < 0.5) {
            m_pos = m_target;
            m_timer.stop();
        }
        m_bar->setValue(qRound(m_pos));
    }

    QScrollBar* m_bar;
    QTimer m_timer;
    QElapsedTimer m_clock;
    double m_pos = 0;
    double m_target = 0;
};

class Filter : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* o, QEvent* e) override
    {
        if (e->type() != QEvent::Wheel || Motion::reduced())
            return false;
        auto* we = static_cast<QWheelEvent*>(e);
        if (!we->pixelDelta().isNull() || we->modifiers() != Qt::NoModifier || we->angleDelta().y() == 0)
            return false;
        auto* viewport = qobject_cast<QWidget*>(o);
        auto* area = viewport ? qobject_cast<QScrollArea*>(viewport->parentWidget()) : nullptr;
        if (!area || area->viewport() != viewport)
            return false;
        QScrollBar* bar = area->verticalScrollBar();
        if (bar->maximum() <= bar->minimum())
            return false;
        // (Glide has no Q_OBJECT, so it is found by name and cast)
        QObject* found = bar->findChild<QObject*>(QStringLiteral("smoothScroll"), Qt::FindDirectChildrenOnly);
        auto* glide = found ? static_cast<Glide*>(found) : new Glide(bar);
        // fine wheels send less than a notch at a time: the target keeps the fraction
        glide->by(-we->angleDelta().y() * double(StepPx) / 120.0);
        return true;
    }
};

}

namespace SmoothScroll {

void install(QApplication& app)
{
    app.installEventFilter(new Filter(&app));
}

}
