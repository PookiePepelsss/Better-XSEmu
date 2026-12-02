#include "app/DevLever.h"
#include "app/Services.h"
#include "shell/MainWindow.h"
#include "theme/Theme.h"
#include "widgets/SmoothScroll.h"
#include "widgets/Icon.h"

#include <QApplication>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif
#include <QAbstractItemView>
#include <QComboBox>
#include <QElapsedTimer>
#include <QPainter>
#include <QScreen>
#include <QStyle>
#include <QScrollArea>
#include <QScrollBar>
#include <cstdio>
#include <QEvent>
#include <QTextStream>
#include <QTimer>
#include <QWidget>

namespace {
// A dropdown's list hangs from its button as one shape (`SettingsKit::Dropdown`): Windows 11 would
// round it and draw its own thin border round it, an outline and a notch where it meets the
// button. Neither here; Windows 10 has neither and ignores the request.
class RoundPopups : public QObject {
public:
    bool eventFilter(QObject* o, QEvent* e) override
    {
#ifdef Q_OS_WIN
        if (e->type() == QEvent::Show && o->inherits("QComboBoxPrivateContainer")) {
            const HWND hwnd = reinterpret_cast<HWND>(static_cast<QWidget*>(o)->winId());
            const DWORD square = 1; // DWMWA_WINDOW_CORNER_PREFERENCE (33): DWMWCP_DONOTROUND
            DwmSetWindowAttribute(hwnd, 33, &square, sizeof square);
            const DWORD noBorder = 0xFFFFFFFE; // DWMWA_BORDER_COLOR (34): DWMWA_COLOR_NONE
            DwmSetWindowAttribute(hwnd, 34, &noBorder, sizeof noBorder);
        }
#else
        Q_UNUSED(o);
        Q_UNUSED(e);
#endif
        return false;
    }
};
}

int main(int argc, char** argv)
{
    // The game host is a native widget; its siblings stay alien so only the host gets a window.
    QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("XSEmuLauncher"));
    QApplication::setOrganizationName(QStringLiteral("XSEmu"));
    QApplication::setApplicationDisplayName(QStringLiteral("NovaEmu"));
    QApplication::setApplicationVersion(QStringLiteral(XSEMU_VERSION));

#ifdef XSEMU_DEV_TOOLS
    DevLever::Options lever;
    QString leverError;
    const bool useLever = DevLever::parse(QApplication::arguments(), &lever, &leverError);
    if (!leverError.isEmpty()) {
        QTextStream(stderr) << leverError << Qt::endl;
        return 2;
    }
    if (lever.listStates) {
        QTextStream(stdout) << DevLever::states().join(QLatin1Char('\n')) << Qt::endl;
        return 0;
    }
    if (useLever && !DevLever::prepare(lever, &leverError)) {
        QTextStream(stderr) << leverError << Qt::endl;
        return 2;
    }
#endif

    Theme::instance().install(app);
    SmoothScroll::install(app);
    app.installEventFilter(new RoundPopups);
    QApplication::setWindowIcon(Icon::appIcon());
    Services services;
    MainWindow window(services);

#ifdef XSEMU_DEV_TOOLS
    if (useLever) {
        DevLever::apply(lever, services, window);
        // XSEMU_POPUP_GRAB=<file>: open the page's first dropdown, grab the screen, say what draws its list
        if (qEnvironmentVariableIsSet("XSEMU_POPUP_GRAB")) {
            QTimer::singleShot(1500, &window, [&window] {
                QComboBox* box = nullptr;
                for (QComboBox* b : window.findChildren<QComboBox*>())
                    if (b->isVisible()) { box = b; break; }
                if (!box) { fprintf(stderr, "POPUP none\n"); QApplication::quit(); return; }
                window.move(60, 60);
                window.raise();
                window.activateWindow();
                QApplication::processEvents();
                box->showPopup();
                QTimer::singleShot(500, box, [box] {
                    QAbstractItemView* v = box->view();
                    fprintf(stderr, "POPUP box=%s view=%s delegate=%s container=%s style=%s\n",
                            box->metaObject()->className(), v->metaObject()->className(),
                            v->itemDelegate()->metaObject()->className(), v->parentWidget()->metaObject()->className(),
                            v->style()->metaObject()->className());
                    QWidget* pop = v->window();
                    const QPoint at = box->mapToGlobal(QPoint(0, 0));
                    fprintf(stderr, "POPUP button=%d,%d %dx%d list=%d,%d %dx%d visible=%d\n", at.x(), at.y(), box->width(), box->height(),
                            pop->x(), pop->y(), pop->width(), pop->height(), int(pop->isVisible()));
                    // the button and its list as they sit on screen, drawn into one picture
                    QPixmap shot(qMax(box->width(), pop->width()) + 40, box->height() + pop->height() + 40);
                    shot.fill(Theme::instance().palette().surface);
                    QPainter painter(&shot);
                    painter.drawPixmap(20, 20, box->grab());
                    painter.save();
                    painter.translate(20 + pop->x() - at.x(), 20 + pop->y() - at.y());
                    if (!pop->mask().isEmpty())
                        painter.setClipRegion(pop->mask());
                    painter.drawPixmap(0, 0, pop->grab());
                    painter.restore();
                    painter.end();
                    shot.save(qEnvironmentVariable("XSEMU_POPUP_GRAB"));
                    QApplication::quit();
                });
            });
        }
        // XSEMU_THEME_BENCH: switch the theme a few times (Theme::refresh prints each step) BENCH
        if (qEnvironmentVariableIsSet("XSEMU_THEME_BENCH")) {
            QTimer::singleShot(1500, &window, [&window] {
                for (int i = 0; i < 4; ++i) {
                    QElapsedTimer t;
                    t.start();
                    Theme::instance().setMode(i % 2 ? Theme::Mode::Dark : Theme::Mode::Light);
                    window.repaint();
                    fprintf(stderr, "THEME switch %.1fms\n", t.nsecsElapsed() / 1e6);
                }
                const QString grab = qEnvironmentVariable("XSEMU_THEME_GRAB");
                if (!grab.isEmpty()) {
                    Theme::instance().setMode(Theme::Mode::Light);
                    QApplication::processEvents();
                    window.grab().save(grab + QStringLiteral("-light.png"));
                    Theme::instance().setMode(Theme::Mode::Dark);
                    QApplication::processEvents();
                    window.grab().save(grab + QStringLiteral("-dark.png"));
                }
                QApplication::quit();
            });
        }
        // XSEMU_SCROLL_BENCH: scroll the page's largest list and time a repaint per step (ms)
        if (qEnvironmentVariableIsSet("XSEMU_SCROLL_BENCH")) {
            QTimer::singleShot(1500, &window, [&window] {
                QScrollArea* best = nullptr;
                for (QScrollArea* a : window.findChildren<QScrollArea*>()) {
                    if (a->isVisible() && a->verticalScrollBar()->maximum() > 0 && (!best || a->verticalScrollBar()->maximum() > best->verticalScrollBar()->maximum()))
                        best = a;
                }
                if (!best) {
                    fprintf(stderr, "BENCH no scrollable list\n");
                    QApplication::quit();
                    return;
                }
                QScrollBar* bar = best->verticalScrollBar();
                double total = 0, worst = 0;
                int n = 0;
                for (int v = 0; v <= bar->maximum(); v += 40, ++n) {
                    QElapsedTimer t;
                    t.start();
                    bar->setValue(v);
                    best->viewport()->repaint();
                    const double ms = t.nsecsElapsed() / 1e6;
                    total += ms;
                    worst = qMax(worst, ms);
                }
                fprintf(stderr, "BENCH steps=%d avg=%.2fms worst=%.2fms range=%d\n", n, total / qMax(n, 1), worst, bar->maximum());
                QApplication::quit();
            });
        }
        return QApplication::exec();
    }
#endif

    // A test lever for the released build, off unless XSEMU_UPDATE_TEST names one. It is armed before
    // the window opens so a restore leaves no window behind, and it is what lets the release's
    // self-update be tested on a machine nobody is clicking at.
    const QString testLever = qEnvironmentVariable("XSEMU_UPDATE_TEST");
    services.updates.armTestLever(testLever);

    window.resize(Metrics::WindowWidth, 800);
    window.show();

    // The emulator answered the control pipe with the new Core: the copy kept in core.old is no longer
    // needed. An update found a few seconds in, so the library is usable at once, and nothing is ever
    // installed without the user asking for it.
    QObject::connect(&services.emulator, &EmulatorController::helloReceived, &services.updates, &UpdateService::noteEmulatorStarted);
    // The lever's install half checks whether or not the user's settings ask for checks: the point of
    // the lever is to run the whole path in a scratch folder with a settings file it wrote itself.
    if (testLever == QLatin1String("install")
        || (services.settings.checkForUpdates() && services.settings.firstLaunchDone()))
        QTimer::singleShot(6000, &services.updates, [&services] { services.updates.check(false); });
    // What a source build needs from this PC, asked at start so the Runners page can say so before
    // anyone starts a download (its Check again asks it again). Runs off the UI thread; a --version
    // per tool is the whole cost.
    {
        QStringList tools;
        for (const RunnerSpec* runner : services.runners.specs()) {
            for (const QString& tool : runner->requiredTools()) {
                if (!tools.contains(tool))
                    tools << tool;
            }
        }
        services.toolchains.check(tools);
    }
    // Each installed runner's own repository, once per start, so the Runners page can offer what its
    // author published since. One request per installed runner, cached; nothing is installed by it.
    if (services.settings.checkForUpdates() && services.settings.firstLaunchDone())
        QTimer::singleShot(8000, &services.runners, [&services] { services.runners.checkForUpdates(); });
#ifdef Q_OS_WIN
    // While a game runs, the launcher's own work (art, cache scans, update checks) drops below normal
    // priority so it never takes a core from the game. Lowered a few seconds after the start: a process
    // starts in its parent's priority class, and the game must not inherit the lowered one.
    auto* yieldTimer = new QTimer(&app);
    yieldTimer->setSingleShot(true);
    yieldTimer->setInterval(5000);
    QObject::connect(yieldTimer, &QTimer::timeout, &app, [&services] {
        if (services.emulator.isActive())
            SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    });
    QObject::connect(&services.emulator, &EmulatorController::stateChanged, &app, [&services, yieldTimer] {
        if (services.emulator.isActive()) {
            if (!yieldTimer->isActive() && GetPriorityClass(GetCurrentProcess()) != BELOW_NORMAL_PRIORITY_CLASS)
                yieldTimer->start();
        } else {
            yieldTimer->stop();
            SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
        }
    });
#endif
    // The launcher's files are staged and its updater script runs: quit so it can replace them.
    QObject::connect(&services.updates, &UpdateService::launcherUpdateReady, &app, &QCoreApplication::quit);
    return QApplication::exec();
}
