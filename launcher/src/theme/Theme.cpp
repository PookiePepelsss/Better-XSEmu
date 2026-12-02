#include "Theme.h"

#include <QWidget>

#include <QApplication>
#include <QStyle>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QStyleHints>

namespace {

QColor rgba(int r, int g, int b, double a)
{
    QColor c(r, g, b);
    c.setAlphaF(static_cast<float>(a));
    return c;
}

QString css(const QColor& c)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alphaF(), 0, 'f', 3);
}

QString firstInstalled(const QStringList& wanted)
{
    const QStringList families = QFontDatabase::families();
    for (const QString& w : wanted) {
        for (const QString& f : families) {
            if (f.compare(w, Qt::CaseInsensitive) == 0)
                return f;
        }
    }
    return {};
}

}

Palette Palette::light()
{
    Palette p;
    p.bg = QColor(0xF7, 0xF7, 0xF7);
    p.surface = QColor(0xF0, 0xF0, 0xF0);
    p.sunken = QColor(0xE8, 0xE8, 0xE8);
    p.hover = QColor(0xEA, 0xEA, 0xEA);
    p.raised = QColor(0xE4, 0xE4, 0xE4);
    p.well = QColor(0xFF, 0xFF, 0xFF);
    p.divider = QColor(0xEA, 0xEA, 0xEA);
    p.text = QColor(0x17, 0x17, 0x17);
    p.text2 = QColor(0x63, 0x63, 0x63);
    p.text3 = QColor(0x8F, 0x8F, 0x8F);
    p.border = QColor(0xE3, 0xE3, 0xE3);
    p.borderStrong = QColor(0xD6, 0xD6, 0xD6);
    p.accent = QColor(0x56, 0x6B, 0xF2);
    p.accentSoft = rgba(86, 107, 242, 0.10);
    p.accentText = QColor(0x41, 0x55, 0xD9);
    p.onAccent = QColor(0xFF, 0xFF, 0xFF);
    p.success = QColor(0x1F, 0x8A, 0x3F);
    p.successSoft = rgba(31, 138, 63, 0.10);
    p.warning = QColor(0x9A, 0x6A, 0x00);
    p.warningSoft = rgba(214, 160, 20, 0.13);
    p.danger = QColor(0xC9, 0x3B, 0x34);
    p.dangerSoft = rgba(201, 59, 52, 0.09);
    p.scrim = rgba(10, 10, 10, 0.38);
    p.panel = QColor(0xF7, 0xF7, 0xF7);
    p.hud = rgba(14, 14, 14, 0.86);
    p.hudText = QColor(0xED, 0xED, 0xED);
    p.hudText2 = QColor(0x9B, 0x9B, 0x9B);
    return p;
}

// The launcher's own dark: near-black page, a lighter frame around each panel, hairlines one step up.
Palette Palette::dark()
{
    Palette p = light(); // the HUD tokens have no dark variant
    p.bg = QColor(0x0C, 0x0C, 0x0C);
    p.surface = QColor(0x11, 0x11, 0x11);
    p.sunken = QColor(0x1A, 0x1A, 0x1A);
    p.hover = QColor(0x17, 0x17, 0x17);
    p.raised = QColor(0x1C, 0x1C, 0x1C);
    p.well = QColor(0x0C, 0x0C, 0x0C);
    p.divider = QColor(0x18, 0x18, 0x18);
    p.text = QColor(0xED, 0xED, 0xED);
    p.text2 = QColor(0x9B, 0x9B, 0x9B);
    p.text3 = QColor(0x6F, 0x6F, 0x6F);
    p.border = QColor(0x20, 0x20, 0x20);
    p.borderStrong = QColor(0x2A, 0x2A, 0x2A);
    p.accent = QColor(0x7B, 0x8F, 0xFF);
    p.accentSoft = rgba(123, 143, 255, 0.14);
    p.accentText = QColor(0xA3, 0xB1, 0xFF);
    p.onAccent = QColor(0x0C, 0x0C, 0x0C);
    p.success = QColor(0x6F, 0xCF, 0x86);
    p.successSoft = rgba(111, 207, 134, 0.12);
    p.warning = QColor(0xE3, 0xB6, 0x6B);
    p.warningSoft = rgba(227, 182, 107, 0.12);
    p.danger = QColor(0xEC, 0x7A, 0x74);
    p.dangerSoft = rgba(236, 122, 116, 0.12);
    p.scrim = rgba(0, 0, 0, 0.62);
    p.panel = QColor(0x0C, 0x0C, 0x0C);
    return p;
}

Theme& Theme::instance()
{
    static Theme* t = new Theme;
    return *t;
}

Theme::Theme()
{
    m_palette = Palette::light();
}

void Theme::install(QApplication& app)
{
    m_app = &app;
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFont base = font(Metrics::TextBase);
    app.setFont(base);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(app.styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (m_mode == Mode::System)
            refresh();
    });
#endif
    refresh();
}

void Theme::setMode(Mode mode)
{
    m_mode = mode;
    refresh();
}

bool Theme::systemIsDark() const
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown)
        return scheme == Qt::ColorScheme::Dark;
#endif
#ifdef Q_OS_WIN
    QSettings personalize(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"), QSettings::NativeFormat);
    if (personalize.contains(QStringLiteral("AppsUseLightTheme")))
        return personalize.value(QStringLiteral("AppsUseLightTheme")).toInt() == 0;
#endif
    return false;
}

void Theme::refresh()
{
    m_dark = m_mode == Mode::Dark || (m_mode == Mode::System && systemIsDark());
    m_palette = m_dark ? Palette::dark() : Palette::light();
    // painting held on every window while the palette, the style sheet and every widget's own
    // `changed` handler run: one repaint at the end, not one per step (the switch's stutter)
    QList<QWidget*> held;
    if (m_app) {
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (w->isVisible() && w->updatesEnabled()) {
                w->setUpdatesEnabled(false);
                held << w;
            }
        }
    }
    if (m_app) {
        QPalette pal;
        pal.setColor(QPalette::Window, m_palette.bg);
        pal.setColor(QPalette::WindowText, m_palette.text);
        pal.setColor(QPalette::Base, m_palette.surface);
        pal.setColor(QPalette::AlternateBase, m_palette.raised);
        pal.setColor(QPalette::Text, m_palette.text);
        pal.setColor(QPalette::PlaceholderText, m_palette.text3);
        pal.setColor(QPalette::Button, m_palette.well);
        pal.setColor(QPalette::BrightText, m_palette.text2);
        pal.setColor(QPalette::Midlight, m_palette.divider);
        pal.setColor(QPalette::LinkVisited, m_palette.accentSoft);
        pal.setColor(QPalette::ButtonText, m_palette.text);
        pal.setColor(QPalette::Highlight, m_palette.accent);
        pal.setColor(QPalette::HighlightedText, m_palette.onAccent);
        pal.setColor(QPalette::ToolTipBase, m_palette.surface);
        pal.setColor(QPalette::ToolTipText, m_palette.text);
        pal.setColor(QPalette::Link, m_palette.accentText);
        pal.setColor(QPalette::Mid, m_palette.borderStrong);
        pal.setColor(QPalette::Disabled, QPalette::Text, m_palette.text3);
        pal.setColor(QPalette::Disabled, QPalette::WindowText, m_palette.text3);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, m_palette.text3);
        m_app->setPalette(pal);
        // (the same text every time: set once, at install)
        if (m_app->styleSheet().isEmpty()) {
            m_app->setStyleSheet(styleSheet());
        } else {
            // A sheet's palette(...) colours are taken when a widget is styled: the few kinds the
            // sheet colours are styled again to take the new palette (a dropdown's list stayed
            // dark on a light page). Dozens of widgets, not the thousands a new sheet re-styles.
            static const char* const kinds[] = {"QAbstractItemView", "QScrollBar", "QLineEdit", "QMenu", "QHeaderView",
                                                "QRadioButton", "QPlainTextEdit", "QTextEdit", "QComboBox", "QComboBoxPrivateContainer"};
            for (QWidget* w : QApplication::allWidgets()) {
                for (const char* kind : kinds) {
                    if (w->inherits(kind)) {
                        w->style()->unpolish(w);
                        w->style()->polish(w);
                        break;
                    }
                }
            }
        }
    }
    emit changed();
    for (QWidget* w : held)
        w->setUpdatesEnabled(true);
}

QColor Theme::color(Role role)
{
    const Palette& p = instance().m_palette;
    switch (role) {
    case Role::Bg: return p.bg;
    case Role::Surface: return p.surface;
    case Role::Sunken: return p.sunken;
    case Role::Hover: return p.hover;
    case Role::Raised: return p.raised;
    case Role::Well: return p.well;
    case Role::Divider: return p.divider;
    case Role::Text: return p.text;
    case Role::Text2: return p.text2;
    case Role::Text3: return p.text3;
    case Role::Border: return p.border;
    case Role::BorderStrong: return p.borderStrong;
    case Role::Accent: return p.accent;
    case Role::AccentSoft: return p.accentSoft;
    case Role::AccentText: return p.accentText;
    case Role::OnAccent: return p.onAccent;
    case Role::Success: return p.success;
    case Role::SuccessSoft: return p.successSoft;
    case Role::Warning: return p.warning;
    case Role::WarningSoft: return p.warningSoft;
    case Role::Danger: return p.danger;
    case Role::DangerSoft: return p.dangerSoft;
    case Role::Scrim: return p.scrim;
    case Role::Panel: return p.panel;
    case Role::Hud: return p.hud;
    case Role::HudText: return p.hudText;
    case Role::HudText2: return p.hudText2;
    }
    return p.text;
}

QColor Theme::toneColor(Tone tone)
{
    switch (tone) {
    case Tone::Neutral: return color(Role::Text3);
    case Tone::Accent: return color(Role::AccentText);
    case Tone::Success: return color(Role::Success);
    case Tone::Warning: return color(Role::Warning);
    case Tone::Danger: return color(Role::Danger);
    }
    return color(Role::Text3);
}

QColor Theme::toneSoft(Tone tone)
{
    switch (tone) {
    case Tone::Neutral: return color(Role::Sunken);
    case Tone::Accent: return color(Role::AccentSoft);
    case Tone::Success: return color(Role::SuccessSoft);
    case Tone::Warning: return color(Role::WarningSoft);
    case Tone::Danger: return color(Role::DangerSoft);
    }
    return color(Role::Sunken);
}

QColor Theme::withAlpha(QColor c, double alpha)
{
    c.setAlphaF(static_cast<float>(c.alphaF() * alpha));
    return c;
}

QString Theme::sansFamily()
{
    static const QString family = [] {
        const QString f = firstInstalled({QStringLiteral("Inter"), QStringLiteral("Inter Variable"), QStringLiteral("Segoe UI Variable Text"),
                                          QStringLiteral("Segoe UI Variable"), QStringLiteral("Segoe UI")});
        return f.isEmpty() ? QFontDatabase::systemFont(QFontDatabase::GeneralFont).family() : f;
    }();
    return family;
}

QString Theme::monoFamily()
{
    static const QString family = [] {
        const QString f = firstInstalled({QStringLiteral("Geist Mono"), QStringLiteral("GeistMono Nerd Font Mono"), QStringLiteral("GeistMono Nerd Font"),
                                          QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"), QStringLiteral("DejaVu Sans Mono")});
        return f.isEmpty() ? QFontDatabase::systemFont(QFontDatabase::FixedFont).family() : f;
    }();
    return family;
}

QFont Theme::font(int px, int weight, double letterSpacingEm)
{
    QFont f(sansFamily());
    f.setPixelSize(px);
    f.setWeight(static_cast<QFont::Weight>(weight));
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setStyleStrategy(QFont::PreferAntialias);
    if (letterSpacingEm != 0.0)
        f.setLetterSpacing(QFont::AbsoluteSpacing, letterSpacingEm * px);
    return f;
}

QFont Theme::mono(int px, int weight)
{
    QFont f(monoFamily());
    f.setStyleHint(QFont::Monospace);
    f.setPixelSize(px);
    f.setWeight(static_cast<QFont::Weight>(weight));
    return f;
}

QString Theme::styleSheet() const
{
    // The same text in both themes: every colour is a palette slot (`refresh` fills them), so a
    // theme switch changes the palette only. A new sheet re-styled every widget of every page,
    // shown or not: 1.1 s of a frozen window on each switch.
    // Slots: text/window-text text, base surface, alternate-base raised, button well,
    // placeholder-text text3, bright-text text2, mid borderStrong, midlight divider,
    // highlight accent, highlighted-text onAccent, link-visited accentSoft.
    return QStringLiteral(
        "QToolTip { background: palette(alternate-base); color: palette(text); border: 1px solid palette(mid); border-radius: 8px; padding: 4px 8px; }\n"
        "QScrollArea, QScrollArea > QWidget > QWidget#scrollContents { background: transparent; border: none; }\n"
        "QScrollBar:vertical { background: transparent; width: 10px; margin: 4px 2px 4px 2px; }\n"
        "QScrollBar::handle:vertical { background: palette(mid); border-radius: 3px; min-height: 40px; margin: 0 1px; }\n"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:vertical:pressed { background: palette(placeholder-text); margin: 0; }\n"
        "QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px 4px 2px 4px; }\n"
        "QScrollBar::handle:horizontal { background: palette(mid); border-radius: 3px; min-width: 40px; margin: 1px 0; }\n"
        "QScrollBar::handle:horizontal:hover { background: palette(placeholder-text); margin: 0; }\n"
        "QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: none; width: 0; height: 0; }\n"
        "QLineEdit { background: palette(button); color: palette(text); border: none; border-radius: 8px; padding: 0 12px; min-height: 32px; selection-background-color: palette(link-visited); }\n"
        "QLineEdit[framed=\"true\"] { border: 1px solid palette(mid); }\n"
        "QLineEdit[framed=\"true\"]:hover { border: 1px solid palette(placeholder-text); }\n"
        "QMenu { background: palette(base); color: palette(text); border: 1px solid palette(mid); border-radius: 12px; padding: 4px; }\n"
        "QMenu::item { padding: 8px 28px 8px 12px; border-radius: 8px; }\n"
        "QMenu::item:selected { background: palette(alternate-base); }\n"
        "QMenu::item:disabled { color: palette(placeholder-text); }\n"
        "QMenu::separator { height: 1px; background: palette(mid); margin: 4px 8px; }\n"
        "QComboBoxPrivateContainer { border: none; background: palette(base); }\n"
        "QComboBox { combobox-popup: 0; background: palette(button); color: palette(text); border: none; border-radius: 8px; padding: 0 12px; min-height: 32px; }\n"
        "QComboBox:hover { background: palette(alternate-base); }\n"
        "QComboBox QAbstractItemView { background: palette(base); color: palette(text); border: none; border-radius: 0px; padding: 4px; selection-background-color: palette(alternate-base); selection-color: palette(text); outline: none; }\n"
        "QComboBox QAbstractItemView::item { min-height: 32px; padding: 0 8px; border-radius: 8px; }\n"
        "QComboBox QAbstractItemView::item:hover { background: palette(alternate-base); }\n"
        "QTableView, QListView, QTreeView { background: transparent; color: palette(text); border: none; gridline-color: palette(midlight); selection-background-color: palette(alternate-base); selection-color: palette(text); }\n"
        "QHeaderView::section { background: transparent; color: palette(placeholder-text); border: none; border-bottom: 1px solid palette(midlight); padding: 8px 0; }\n"
        "QRadioButton { spacing: 8px; }\n"
        "QRadioButton::indicator { width: 12px; height: 12px; border-radius: 8px; border: 2px solid palette(placeholder-text); background: palette(base); }\n"
        "QRadioButton::indicator:hover { border-color: palette(bright-text); }\n"
        "QRadioButton::indicator:checked { border: 5px solid palette(highlight); background: palette(highlighted-text); width: 6px; height: 6px; }\n"
        "QPlainTextEdit, QTextEdit { background: palette(button); color: palette(text); border: 1px solid palette(mid); border-radius: 12px; padding: 4px; selection-background-color: palette(link-visited); }\n");
}
