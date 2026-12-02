#include "Sections.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "core/Format.h"
#include "core/HardwareInfo.h"
#include "core/LaunchConfig.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

namespace {

// A drop-down bound to a launcher default for an xcl.toml key ("Default" leaves the title's value).
QComboBox* xclDropdown(Services& s, const QString& key, const QList<QPair<QString, QVariant>>& items, QWidget* owner, int width = 220)
{
    const QVariant stored = s.settings.xclDefault(key);
    auto* box = SettingsKit::dropdown(items, stored.isValid() ? stored : items.first().second, width);
    QObject::connect(box, &QComboBox::activated, owner, [&s, key, box] { s.settings.setXclDefault(key, box->currentData()); });
    return box;
}

}

// Theme and the in-game bar are launcher settings. display_mode, raytracing, present and
// d3d12_adapter are launcher defaults written into each title's xcl.toml at launch (LaunchConfig); the
// display mode, adapter and raytracing rows say so when the run profile or the environment sets the
// variable XSEmu reads instead.
QWidget* SettingsSections::graphics(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        QStringLiteral("Graphics"), QStringLiteral("How the launcher looks and how the game image reaches the screen. VIctory-NVIDIA renders with Direct3D 12."));
    sec.caps(QStringLiteral("Launcher"));
    auto* theme = new SegmentedControl({QStringLiteral("System"), QStringLiteral("Light"), QStringLiteral("Dark")});
    theme->setCurrentIndex(int(s.settings.theme()));
    QObject::connect(theme, &SegmentedControl::currentChanged, sec.page, [&s](int i) { s.settings.setTheme(AppSettings::ThemeMode(i)); });
    sec.row(QStringLiteral("Theme"), QStringLiteral("System follows the Windows app mode."), theme);

    sec.caps(QStringLiteral("Window"));
    auto* start = new SegmentedControl({QStringLiteral("Window"), QStringLiteral("Fullscreen")});
    start->setCurrentIndex(s.settings.startFullscreen() ? 1 : 0);
    QObject::connect(start, &SegmentedControl::currentChanged, sec.page, [&s](int i) { s.settings.setStartFullscreen(i == 1); });
    sec.row(QStringLiteral("Start games in"), QStringLiteral("F11 switches while a game runs."), start);
    auto* bar = SettingsKit::dropdown({{QStringLiteral("Always shown"), false}, {QStringLiteral("Auto-hide"), true}}, s.settings.windowGameBarAutoHide(), 160);
    QObject::connect(bar, &QComboBox::activated, sec.page, [&s, bar] { s.settings.setWindowGameBarAutoHide(bar->currentData().toBool()); });
    sec.row(QStringLiteral("Game bar in a window"), QStringLiteral("The bar is also the window's title bar, so it stays by default."), bar);

    sec.caps(QStringLiteral("Image"));
    auto* scaling = new SegmentedControl({QStringLiteral("Letterbox"), QStringLiteral("Stretch")});
    scaling->setCurrentIndex(s.settings.xclDefault(QStringLiteral("nova_scaling")).toString() == QLatin1String("stretch") ? 1 : 0);
    QObject::connect(scaling, &SegmentedControl::currentChanged, sec.page,
                     [&s](int i) { s.settings.setXclDefault(QStringLiteral("nova_scaling"), i == 1 ? QStringLiteral("stretch") : QStringLiteral("letterbox")); });
    sec.row(QStringLiteral("Scaling"), QStringLiteral("In fullscreen, keep the game's shape with black bars or stretch it to fill the screen."), scaling);


    sec.caps(QStringLiteral("GPU"));
    auto* gpu = SettingsKit::status({}, Theme::Role::Text);
    gpu->setWordWrap(true);
    SettingsKit::Row* gpuRow = sec.row(QStringLiteral("Graphics card"), {}, gpu);
    QList<QPair<QString, QVariant>> adapters{{QStringLiteral("Auto (high-performance GPU)"), QStringLiteral("auto")},
                                             {QStringLiteral("WARP (software, very slow)"), QStringLiteral("warp")}};
    const QVariant storedAdapter = s.settings.xclDefault(QStringLiteral("d3d12_adapter"));
    if (storedAdapter.isValid() && std::none_of(adapters.cbegin(), adapters.cend(), [&](const auto& a) { return a.second == storedAdapter; }))
        adapters.append({storedAdapter.toString(), storedAdapter});
    auto* adapter = xclDropdown(s, QStringLiteral("d3d12_adapter"), adapters, sec.page, 260);
    sec.row(QStringLiteral("D3D12 adapter"), QStringLiteral("The GPU VIctory-NVIDIA renders on."), adapter);
    // the hardware is read in the background when the launcher starts; fill it in when it lands
    const auto showHardware = [&s, gpu, gpuRow, adapter] {
        const HardwareInfo& hw = s.hardware.info();
        const QString vram = hw.dedicatedVramBytes > 0 ? QStringLiteral(" · %1 VRAM").arg(Format::gigabytes(qint64(hw.dedicatedVramBytes), 0)) : QString();
        gpu->setText(s.hardware.ready() ? hw.gpuNameOrUnknown() + vram : s.hardware.gpuLabel());
        gpuRow->setHelp(hw.totalRamBytes > 0 ? QStringLiteral("What Windows reports for this PC. RAM: %1.").arg(Format::gigabytes(qint64(hw.totalRamBytes), 0))
                                             : QStringLiteral("What Windows reports for this PC."));
        if (!hw.gpuName.isEmpty() && adapter->findData(hw.gpuName) < 0)
            adapter->insertItem(1, hw.gpuName, hw.gpuName);
    };
    showHardware();
    QObject::connect(&s.hardware, &HardwareMonitor::changed, sec.page, showHardware);

    QObject::connect(&s.settings, &AppSettings::changed, sec.page, [&s, theme, bar](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::Theme))
            theme->setCurrentIndex(int(s.settings.theme()));
        else if (key == QLatin1String(AppSettings::Key::WindowGameBarAutoHide))
            bar->setCurrentIndex(s.settings.windowGameBarAutoHide() ? 1 : 0);
    });
    sec.finish();
    return sec.page;
}
