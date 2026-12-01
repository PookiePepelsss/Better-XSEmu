#include "Motion.h"

#include <QColor>
#include <QLayout>
#include <QPainter>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QStackedWidget>
#include "theme/Theme.h"
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace Motion {

bool reduced()
{
    static const bool value = [] {
        if (qEnvironmentVariableIntValue("XSEMU_REDUCED_MOTION") == 1)
            return true;
#ifdef Q_OS_WIN
        BOOL animations = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0))
            return animations == FALSE;
#endif
        return false;
    }();
    return value;
}

QColor mix(const QColor& a, const QColor& b, qreal t)
{
    if (t <= 0)
        return a;
    if (t >= 1)
        return b;
    const auto lerp = [t](float x, float y) { return x + (y - x) * float(t); };
    QColor c;
    c.setRgbF(lerp(a.redF(), b.redF()), lerp(a.greenF(), b.greenF()), lerp(a.blueF(), b.blueF()), lerp(a.alphaF(), b.alphaF()));
    return c;
}

void reveal(QWidget* w, bool show)
{
    auto* anim = w->findChild<QPropertyAnimation*>(QStringLiteral("motionReveal"), Qt::FindDirectChildrenOnly);
    const bool animating = anim && anim->state() == QAbstractAnimation::Running;
    // isHidden, not isVisible: a widget under a hidden page still takes the request
    const bool heading = animating ? anim->endValue().toInt() > 0 : !w->isHidden();
    if (show == heading && (animating || !w->isHidden() == show))
        return;
    if (Motion::reduced() || !w->window()->isVisible() || (w->parentWidget() && !w->parentWidget()->isVisible())) {
        if (anim)
            anim->stop();
        w->setMaximumHeight(QWIDGETSIZE_MAX);
        w->setVisible(show);
        return;
    }
    if (!anim) {
        anim = new QPropertyAnimation(w, "maximumHeight", w);
        anim->setObjectName(QStringLiteral("motionReveal"));
        anim->setDuration(Base + 40);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(anim, &QAbstractAnimation::finished, w, [w, anim] {
            if (anim->endValue().toInt() == 0)
                w->hide();
            w->setMaximumHeight(QWIDGETSIZE_MAX);
        });
        // opening: the height it ends at follows the width the layout gives it now (the first
        // guess used the width it had while hidden, so the end was a pixel or a line off and the
        // layout snapped it once the cap went)
        QObject::connect(anim, &QVariantAnimation::valueChanged, w, [w, anim] {
            const int end = anim->endValue().toInt();
            if (end <= 0)
                return;
            int natural = w->hasHeightForWidth() ? w->heightForWidth(w->width()) : w->sizeHint().height();
            natural = qMax(natural, w->minimumSizeHint().height());
            if (natural > 0 && natural != end)
                anim->setEndValue(natural);
        });
    }
    const int from = w->isVisible() ? w->height() : 0;
    anim->stop();
    w->setMinimumHeight(0);
    int to = 0;
    if (show) {
        w->setMaximumHeight(from);
        w->show();
        to = w->hasHeightForWidth() ? w->heightForWidth(w->width()) : w->sizeHint().height();
        to = qMax(to, w->minimumSizeHint().height());
    }
    anim->setStartValue(from);
    anim->setEndValue(qMax(show ? 1 : 0, to));
    anim->start();
}

void switchTo(QStackedWidget* stack, QWidget* next)
{
    if (stack->currentWidget() == next)
        return;
    // at once: the 8 px rise rounded to whole pixels sat a pixel high for most of its tail and
    // then dropped (the "1 px after"), and the veil over the page repainted every widget of the
    // page on each frame (the switch's lag)
    stack->setCurrentWidget(next);
}

}

Tween::Tween(QWidget* target, int ms, QEasingCurve curve, qreal initial)
    : QObject(target)
    , m_widget(target)
    , m_value(initial)
    , m_goal(initial)
{
    m_anim.setDuration(ms);
    m_anim.setEasingCurve(curve);
    connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_value = v.toReal();
        if (m_widget)
            m_widget->update();
        emit stepped(m_value);
    });
}

void Tween::to(qreal target)
{
    if (qFuzzyCompare(target + 1, m_goal + 1) && (running() || qFuzzyCompare(m_value + 1, target + 1)))
        return;
    m_goal = target;
    if (Motion::reduced() || !m_widget || !m_widget->isVisible()) {
        set(target);
        return;
    }
    m_anim.stop();
    m_anim.setStartValue(m_value);
    m_anim.setEndValue(target);
    m_anim.start();
}

void Tween::set(qreal value)
{
    m_anim.stop();
    m_goal = value;
    m_value = value;
    if (m_widget)
        m_widget->update();
    emit stepped(m_value);
}
