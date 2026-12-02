#include "Sections.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "core/LaunchConfig.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QTimer>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
// The XInput slots with a controller in them (XSEmu reads the first one, hle/gameinput.rs). Empty
// when xinput1_4.dll is missing.
QList<int> connectedControllers()
{
    QList<int> pads;
    using GetState = DWORD(WINAPI*)(DWORD, void*);
    static const GetState getState = [] {
        HMODULE h = LoadLibraryW(L"xinput1_4.dll");
        return h ? reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(h, "XInputGetState"))) : nullptr;
    }();
    if (!getState)
        return pads;
    for (DWORD i = 0; i < 4; ++i) {
        unsigned char state[16] = {};
        if (getState(i, state) == ERROR_SUCCESS)
            pads << int(i) + 1;
    }
    return pads;
}
#endif


}

// keyboard_mouse and mouse_sensitivity: launcher defaults written into each title's xcl.toml at launch
// (LaunchConfig). The keys are the in-game shortcuts the emulator forwards ({"ev":"key"}) and the
// in-game view handles.
QWidget* SettingsSections::input(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        QStringLiteral("Input"), QStringLiteral("Keyboard, mouse and controller. In fullscreen, Esc leaves fullscreen; in a window it goes to the game."));
    sec.caps(QStringLiteral("Keys"));
    sec.row(QStringLiteral("XSEmu VIctory-NVIDIA's menu"), QStringLiteral("DLSS, frame generation, resolution and VIctory-NVIDIA's other switches."), SettingsKit::keyCap(QStringLiteral("F1")));
    sec.row(QStringLiteral("Fullscreen"), {}, SettingsKit::keyCap(QStringLiteral("F11")));
    sec.row(QStringLiteral("Leave fullscreen"), QStringLiteral("In a window, Esc goes to the game."), SettingsKit::keyCap(QStringLiteral("Esc")));

    sec.caps(QStringLiteral("Controller"));
    auto* pad = SettingsKit::status({});
    SettingsKit::Row* padRow = sec.row(QStringLiteral("Controller"), {}, pad);
    const auto pollPads = [pad, padRow] {
#ifdef Q_OS_WIN
        const QList<int> pads = connectedControllers();
        pad->setText(pads.isEmpty() ? QStringLiteral("Not connected") : QStringLiteral("Connected"));
        pad->setRole(pads.isEmpty() ? Theme::Role::Text3 : Theme::Role::Success);
        padRow->setHelp(pads.isEmpty() ? QStringLiteral("Connect an Xbox or other XInput controller. VIctory-NVIDIA uses the first one as the console's gamepad.")
                                        : QStringLiteral("Connected over XInput, slot %1. Used as the console's first gamepad.").arg(pads.first()));
#else
        pad->setText(QStringLiteral("Windows only"));
        pad->setRole(Theme::Role::Text3);
        padRow->setHelp(QStringLiteral("VIctory-NVIDIA reads the first XInput controller of the PC as the console's gamepad."));
#endif
    };
    pollPads();
    auto* timer = new QTimer(sec.page);
    timer->setInterval(2000);
    QObject::connect(timer, &QTimer::timeout, sec.page, pollPads);
    timer->start();

    auto* kbm = new Toggle;
    const auto kbmValue = [&s] { return LaunchConfig::typed(QStringLiteral("keyboard_mouse"), s.settings.xclDefault(QStringLiteral("keyboard_mouse"))); };
    kbm->setChecked(kbmValue().isValid() ? kbmValue().toBool() : true);
    QObject::connect(kbm, &Toggle::toggled, sec.page, [&s](bool on) { s.settings.setXclDefault(QStringLiteral("keyboard_mouse"), on); });
    sec.row(QStringLiteral("Keyboard and mouse as gamepad"),
            QStringLiteral("WASD the left stick, the mouse the right stick, the mouse buttons the triggers, the wheel the bumpers. VIctory-NVIDIA holds the cursor in the game window while this is on."),
            kbm);


    sec.finish();
    return sec.page;
}
