#include "Sections.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "widgets/Toggle.h"

// On at start: AppSettings::overlayDefault. XSEmu Nova gets it as VICTORY_FPS_LINE=1 (its frame-rate
// line at the top of the picture); position, size and what it shows are Nova's own, so none is offered.
QWidget* SettingsSections::overlay(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        QStringLiteral("Overlay"), QStringLiteral("VIctory-NVIDIA draws the overlay inside the game image, so it shows up in captures and costs no extra window."));
    sec.caps(QStringLiteral("Display"));
    auto* on = new Toggle;
    on->setChecked(s.settings.overlayDefault());
    QObject::connect(on, &Toggle::toggled, &s.settings, &AppSettings::setOverlayDefault);
    sec.row(QStringLiteral("Frame rate overlay"), QStringLiteral("Shown at the top of the picture when a game starts. VIctory-NVIDIA's F1 menu turns it off in game."), on);
    QObject::connect(&s.settings, &AppSettings::changed, sec.page, [&s, on](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::OverlayDefault))
            on->setChecked(s.settings.overlayDefault());
    });
    sec.finish();
    return sec.page;
}
