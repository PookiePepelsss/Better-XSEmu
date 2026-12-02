#include "Runner.h"

#include "CustomRunner.h"
#include "Game.h"
#include "Paths.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include <QDir>
#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QThread>
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QString RunnerSpec::pinnedVersion() const
{
    if (install == Install::ReleaseAsset)
        return releaseTag;
    if (buildsFromArchive())
        return releaseTag;
    if (install == Install::BuildFromSource)
        return custom ? commit : commit.left(7);
    return {};
}

QStringList RunnerSpec::requiredTools() const
{
    QStringList out = toolchains;
    const auto add = [&out](const QString& tool) {
        if (!tool.isEmpty() && !out.contains(tool))
            out << tool;
    };
    for (const QStringList& step : buildSteps) {
        if (step.isEmpty())
            continue;
        const QString program = QFileInfo(step.first()).fileName().toLower();
        if (program == QLatin1String("cargo") || program == QLatin1String("rustc")) {
            add(QStringLiteral("rust"));
        } else if (program == QLatin1String("cmake")) {
            add(QStringLiteral("cmake"));
            // a cmake build runs the generator it was configured with; the launcher's builds are Ninja ones
            for (const QString& arg : step) {
                if (arg.contains(QLatin1String("ninja"), Qt::CaseInsensitive))
                    add(QStringLiteral("ninja"));
            }
        } else if (program == QLatin1String("ninja")) {
            add(QStringLiteral("ninja"));
        } else if (program == QLatin1String("git")) {
            add(QStringLiteral("git"));
        } else if (program.startsWith(QLatin1String("msbuild")) || program == QLatin1String("cl") || program == QLatin1String("link")) {
            add(QStringLiteral("msvc"));
        }
    }
    return out;
}

QString RunnerSpec::precacheUnsupportedReason() const
{
    return QStringLiteral("%1 has no shader pre-cache; it builds what it needs while the game runs.").arg(name);
}

QString RunnerSpec::runtimeProblem() const
{
    if (runtimeFile.isEmpty() || !Runners::onWindows10())
        return {};
    const QString beside = isBundled() ? QFileInfo(bundledProgram()).absolutePath() : installDir();
    const QString path = QDir(beside).filePath(runtimeFile);
    if (QFileInfo::exists(path))
        return {};
    return QStringLiteral("%1 cannot start on Windows 10 without %2 beside it, and that file is not there. %3")
        .arg(name, QDir::toNativeSeparators(path), runtimeHint);
}

bool RunnerSpec::isPinned() const
{
#ifndef Q_OS_WIN
    if (windowsOnly)
        return false;
#endif
    switch (install) {
    case Install::BuiltIn: return true;
    case Install::Bundled: return false; // it ships with the launcher: there is nothing to install
    case Install::ReleaseAsset: return !releaseTag.isEmpty() && !assetName.isEmpty() && assetSha256.size() == 64;
    case Install::BuildFromSource:
        return buildsFromArchive() ? !releaseTag.isEmpty() && !assetName.isEmpty() && !assetUrl.isEmpty() && assetSha256.size() == 64
                                   : commit.size() == 40;
    }
    return false;
}

QString RunnerSpec::downloadUrl() const
{
    if (!assetUrl.isEmpty())
        return QString(assetUrl).replace(QLatin1String("{tag}"), releaseTag);
    return QStringLiteral("https://github.com/%1/releases/download/%2/%3").arg(repo, releaseTag, assetName);
}

QString RunnerSpec::sourceLabel() const
{
    if (!repo.isEmpty())
        return QStringLiteral("github.com/%1").arg(repo);
    const QUrl url(downloadUrl());
    return url.host() + url.path();
}

QString RunnerSpec::dataDir() const { return Paths::runnerDir(id); }
QString RunnerSpec::installDir() const
{
    return QDir(dataDir()).filePath(install == Install::BuildFromSource ? QStringLiteral("bin") : QStringLiteral("app"));
}

QString RunnerSpec::checkoutDir() const { return QDir(dataDir()).filePath(QStringLiteral("s")); }
QString RunnerSpec::bundledProgram() const
{
    if (!isBundled() || executable.isEmpty())
        return {};
    return QDir(Paths::coreDir()).filePath(executable);
}
QString RunnerSpec::targetDir() const { return QDir(dataDir()).filePath(QStringLiteral("t")); }

QList<QPair<QString, QString>> RunnerSpec::tokens(const QString& gameDir, const QString& gameExe, const QString& titleId,
                                                  const QString& deviceType, quintptr hostHwnd) const
{
    const auto native = [](const QString& path) { return QDir::toNativeSeparators(path); };
    return {{QStringLiteral("gameDir"), native(gameDir)},
            {QStringLiteral("gameExe"), native(gameExe)},
            {QStringLiteral("gameExeDir"), gameExe.isEmpty() ? QString() : native(QFileInfo(gameExe).absolutePath())},
            {QStringLiteral("titleId"), titleId},
            {QStringLiteral("console"), deviceType == QLatin1String("anaconda") ? QStringLiteral("series-x") : QStringLiteral("series-s")},
            {QStringLiteral("consoleType"), deviceType == QLatin1String("anaconda") ? QStringLiteral("anaconda") : QStringLiteral("lockhart")},
            {QStringLiteral("seriesS"), deviceType == QLatin1String("anaconda") ? QString() : QStringLiteral("--series-s")},
            {QStringLiteral("runnerDir"), native(dataDir())},
            {QStringLiteral("installDir"), native(installDir())},
            {QStringLiteral("cacheDir"), native(resolvedCacheDir())},
            {QStringLiteral("jobs"), QString::number(qMax(1, QThread::idealThreadCount()))},
            {QStringLiteral("rtFlag"), QStringLiteral("--no-rt")},
            {QStringLiteral("hostHwnd"), QStringLiteral("0x%1").arg(hostHwnd, 0, 16)}};
}

QString RunnerSpec::resolvedCacheDir() const
{
    if (cacheDir.isEmpty())
        return {};
    const QString d = QDir::cleanPath(expand(cacheDir, {{QStringLiteral("runnerDir"), dataDir()}, {QStringLiteral("installDir"), installDir()}}));
    return QDir::isAbsolutePath(d) ? d : QDir(Paths::localAppDataDir()).filePath(d);
}

QString RunnerSpec::settingValue(const Setting& setting, const QVariantMap& overrides)
{
    const QString value = overrides.value(setting.key).toString();
    // only what the runner declares: a stale or hand-edited choice is the runner's own default
    return setting.values.contains(value) ? value : QString();
}

QList<QPair<QString, QString>> RunnerSpec::settingEnvironment(const QVariantMap& overrides) const
{
    QList<QPair<QString, QString>> out;
    for (const Setting& s : settings) {
        const QString value = settingValue(s, overrides);
        if (!s.variable.isEmpty() && !value.isEmpty())
            out << qMakePair(s.variable, value);
    }
    return out;
}

QStringList RunnerSpec::runArguments(const QList<QPair<QString, QString>>& tokens, const QHash<QString, bool>& choices, const QVariantMap& overrides) const
{
    QStringList out = expand(launchArgs, tokens);
    for (const Option& o : options)
        out << expand(optionOn(o, choices) ? o.arguments : o.offArguments, tokens);
    for (const Setting& s : settings) {
        const QString value = settingValue(s, overrides);
        if (s.arguments.isEmpty() || value.isEmpty())
            continue;
        QList<QPair<QString, QString>> values = tokens;
        values << qMakePair(QStringLiteral("value"), value);
        // a "WxH" value also gives {width} and {height}
        values << qMakePair(QStringLiteral("width"), value.section(QLatin1Char('x'), 0, 0))
               << qMakePair(QStringLiteral("height"), value.section(QLatin1Char('x'), 1, 1));
        out << expand(s.arguments, values);
    }
    return out;
}

QProcessEnvironment RunnerSpec::processEnvironment(const QList<QPair<QString, QString>>& values, const QHash<QString, bool>& choices,
                                                   bool prepareDirectories, const QVariantMap& overrides) const
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& name : clearEnvironment)
        env.remove(name);
    QList<QPair<QString, QString>> all = environment;
    for (const Option& o : options) {
        if (optionOn(o, choices))
            all += o.environment;
    }
    all += settingEnvironment(overrides);
    for (const auto& [name, value] : all) {
        const QString v = expand(value, values);
        env.insert(name, v);
        if (prepareDirectories && !v.isEmpty() && name.endsWith(QLatin1String("_DIR")))
            QDir().mkpath(v);
    }
    return env;
}

QString RunnerSpec::writeConfig(const QList<QPair<QString, QString>>& values) const
{
    if (configFile.isEmpty())
        return {};
    const auto quoted = [](QString s) {
        s.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\""));
        return QLatin1Char('"') + s + QLatin1Char('"');
    };
    QString text = QStringLiteral("# Written by NovaEmu before every run and pre-cache of %1; changes here are replaced.\n[paths]\n").arg(name);
    for (const ConfigPath& p : configPaths) {
        const QString value = expand(p.value, values);
        if (value.isEmpty())
            continue;
        const QString path = QDir::toNativeSeparators(QDir::cleanPath(value));
        if (p.create && !QDir().mkpath(path))
            return QStringLiteral("NovaEmu could not create %1.").arg(path);
        text += p.key + QStringLiteral(" = ") + quoted(path) + QLatin1Char('\n');
    }
    const QString file = QDir::cleanPath(expand(configFile, values));
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit())
        return QStringLiteral("NovaEmu could not write %1: %2").arg(QDir::toNativeSeparators(file), f.errorString());
    return {};
}

QString RunnerSpec::cloneUrl() const
{
    if (repo.contains(QLatin1String("://")) || QDir::isAbsolutePath(repo))
        return repo; // a feed may point at a local repository
    return QStringLiteral("https://github.com/%1.git").arg(repo);
}

QStringList RunnerSpec::fetchUrls() const { return remotes.isEmpty() ? QStringList{cloneUrl()} : remotes; }

QString RunnerSpec::expand(const QString& arg, const QList<QPair<QString, QString>>& values)
{
    QString a = arg;
    for (const auto& [key, value] : values)
        a.replace(QLatin1Char('{') + key + QLatin1Char('}'), value);
    return a;
}

QStringList RunnerSpec::expand(const QStringList& args, const QList<QPair<QString, QString>>& values)
{
    QStringList out;
    out.reserve(args.size());
    for (const QString& a : args) {
        const QString value = expand(a, values);
        if (!value.isEmpty())
            out << value;
    }
    return out;
}

namespace Runners {

namespace {

QList<RunnerSpec> build()
{
    QList<RunnerSpec> list;


    // XCL Nova, the default for Xbox games: our build of XCL (nova/, upstream XCL with this
    // project's fixes), a general compatibility layer for the Series GDK catalogue rather than one
    // title's. It ships beside the launcher as core\XCLNova.exe; `run <folder>` in its own window.
    RunnerSpec xcl;
    xcl.id = QLatin1String(DefaultRunner);
    xcl.name = QStringLiteral("XCL Nova");
    xcl.repo = QStringLiteral("xcl-dev/xcl");
    xcl.badge = QStringLiteral("Any GPU");
    xcl.summary = QStringLiteral("Built in. Our improved XCL: a compatibility layer for the wider GDK catalogue, not one title. The default.");
    xcl.licence = QStringLiteral("GPL-3.0");
    xcl.note = QStringLiteral("It needs DXC from the Windows SDK and, on Windows 10, the D3D12 Agility SDK beside XCLNova.exe.");
    xcl.windowsOnly = true;
    xcl.install = RunnerSpec::Install::Bundled;
    xcl.executable = QStringLiteral("XCLNova.exe");
    xcl.launchArgs = {QStringLiteral("run"), QStringLiteral("{gameDir}")};
    // its warm-up: every shader of the title's packs translated and compiled into the cache, then the
    // pipelines earlier runs recorded; both read the game folder and print "done/total" lines
    xcl.precache = {{{QStringLiteral("shaders"), QStringLiteral("{gameDir}"), QStringLiteral("--precompile")}, {}, false,
                     RunnerSpec::PrecacheCancel::Kill, QStringLiteral("Compiling shaders")},
                    {{QStringLiteral("pso-precompile"), QStringLiteral("{gameDir}"), QStringLiteral("--used")}, {}, false,
                     RunnerSpec::PrecacheCancel::Kill, QStringLiteral("Building pipelines")}};
    xcl.precacheMethod = QStringLiteral("XCLNova.exe shaders --precompile");
    xcl.precacheNote = QStringLiteral("Compiles the game's shaders, then builds the pipelines earlier runs used. The first pre-cache of a large game can take hours.");
    xcl.stop = RunnerSpec::Stop::CloseWindow;
    xcl.stopGraceMs = 10000;
    xcl.embed = RunnerSpec::Embed::Docked;

    // The Xbox runners: VIctory forks for any Xbox title. They share VIctory's `run <exe> --console`,
    // its VICTORY_* paths (jaxe takes the old names too) and its `warm`, so they are made the way a
    // user-added fork is (CustomRunner::victory), with `warm` as the warm-up step.
    // `warm` prints a line only every 1000 pipelines; the file it adds each made one to moves the bar between
    const RunnerSpec::PrecacheStep warm{{QStringLiteral("warm")}, QStringLiteral("victory-warm"), false, RunnerSpec::PrecacheCancel::Kill,
                                        QStringLiteral("Building pipelines"), {QStringLiteral("{cacheDir}/pipelines/known-pipelines.bin")},
                                        {}, QStringLiteral("{cacheDir}/pipelines/warm-done.txt")};
    const auto fork = [&warm](const QString& id, const QString& name, const QString& repo, const QString& commit, const QString& tree) {
        RunnerSpec r = *CustomRunner::victory(repo, QJsonObject{{QStringLiteral("commit"), commit}, {QStringLiteral("tree"), tree},
                                                                {QStringLiteral("needsTables"), false}});
        r.id = id;
        r.name = name;
        r.custom = false;
        r.badge.clear();
        r.precache = {warm};
        r.precache.first().nothingNote = QStringLiteral("Play once with %1 to record pipelines, then warm up.").arg(name);
        r.precacheMethod = QStringLiteral("%1 warm").arg(r.executable);
        r.precacheNote = QStringLiteral("Builds pipelines recorded while playing with %1. Play once before starting a pre-cache.").arg(name);
        r.stop = RunnerSpec::Stop::CloseWindow;
        r.stopGraceMs = 10000;
        return r;
    };
    const auto release = [](RunnerSpec& r, const QString& tag, const QString& asset, const QString& sha256, const QString& exe) {
        r.install = RunnerSpec::Install::ReleaseAsset;
        r.commit.clear();
        r.tree.clear();
        r.toolchains.clear();
        r.buildSteps.clear();
        r.artifacts.clear();
        r.releaseTag = tag;
        r.assetName = asset;
        r.assetSha256 = sha256;
        r.executable = exe;
        r.precacheMethod = QStringLiteral("%1 warm").arg(exe);
    };

    RunnerSpec fh = fork(QStringLiteral("foxhound"), QStringLiteral("Foxhound"), QStringLiteral("readmet3xt-lab/foxhound"), QString(40, QLatin1Char('0')), QString(40, QLatin1Char('0'))); // a release: no commit
    release(fh, QStringLiteral("v0.8.2"), QStringLiteral("foxhound-windows-x64.zip"),
            QStringLiteral("cef02b7ced6347a59dde0e3088c14bb6e6255034d0451a3121804261908b72ee"), QStringLiteral("victory.exe"));
    fh.badge = QStringLiteral("NVIDIA · AMD");
    fh.summary = QStringLiteral("Xbox Series compatibility layer for NVIDIA RTX and AMD Radeon, with DLSS or FSR.");
    fh.note = QStringLiteral("Developed on NVIDIA RTX; AMD cards run with FSR in DLSS's place. DLSS needs NVIDIA's Streamline SDK, FSR AMD's FidelityFX SDK.");

    RunnerSpec jx = fork(QStringLiteral("jaxe"), QStringLiteral("jaxe"), QStringLiteral("eikkapine/jaxe"), QString(40, QLatin1Char('0')), QString(40, QLatin1Char('0'))); // a release: no commit
    release(jx, QStringLiteral("v2026.12.01.1"), QStringLiteral("jaxe-v2026.12.01.1.zip"),
            QStringLiteral("eae7678a603ad36b41bdda79e500d373201192ffeb81bfa4457d5d7824273920"), QStringLiteral("jaxe.exe"));
    jx.badge = QStringLiteral("AMD");
    jx.summary = QStringLiteral("VIctory fork tuned for steady frame pacing on AMD Radeon.");
    jx.note = QStringLiteral("Started here directly, so its own launcher's per-PC tuning (jaxe.ini) is not applied.");

    RunnerSpec rv = fork(QStringLiteral("revictory"), QStringLiteral("ReVIctory"), QStringLiteral("ReTerryDavis/ReVIctory"),
                         QStringLiteral("925ac0a32f6a05c31373a2843bc555f57afba4f7"), QStringLiteral("0b623e01353da200ac318d2001c59a02a404d908"));
    rv.badge = QStringLiteral("AMD");
    rv.summary = QStringLiteral("VIctory fork for AMD RDNA 4 (Radeon RX 9070 XT), aiming for a steady 30 fps, with FSR.");
    rv.note = QStringLiteral("It publishes no releases, so it is built on this PC from the pinned commit (Rust and the Visual Studio C++ tools).");
    list << xcl << fh << jx << rv; // the default first

    // KytyPS5: a PlayStation 5 translation layer, so the only runner here for PS5 games (and only for
    // them). `kyty_emulator --game <dir>`; its own window, closed to stop. Newer releases are in the
    // version picker: each asset name carries its tag, which the picker swaps for the chosen one.
    RunnerSpec ky;
    ky.id = QLatin1String(KytyPS5);
    ky.name = QStringLiteral("KytyPS5");
    ky.repo = QStringLiteral("KytyPS5/KytyPS5");
    ky.badge = QStringLiteral("PS5");
    ky.platform = RunnerSpec::Platform::Ps5;
    ky.summary = QStringLiteral("PlayStation 5 translation layer (Vulkan). Runs PS5 games: a folder with eboot.bin and sce_sys.");
    ky.licence = QStringLiteral("GPL-2.0");
    ky.note = QStringLiteral("Use only games you dumped from your own console. Compatibility varies by title; see the KytyPS5 compatibility list.");
    ky.windowsOnly = true;
    ky.install = RunnerSpec::Install::ReleaseAsset;
    ky.releaseTag = QStringLiteral("KytyPS5-2026-11-30-86a5da1");
    ky.assetName = QStringLiteral("KytyPS5-2026-11-30-86a5da1-Windows-x64.zip");
    ky.assetSha256 = QStringLiteral("5966e12660199c9d58f7a64de88eb84592f9bc0f869816496655ee1b2f82354b");
    ky.executable = QStringLiteral("kyty_emulator.exe");
    ky.launchArgs = {QStringLiteral("--game"), QStringLiteral("{gameDir}")};
    ky.settings = {{QStringLiteral("presentMode"), QStringLiteral("Present mode"),
                    QStringLiteral("--present-mode: Mailbox (default) is smooth without tearing; Fifo is vsync; Immediate has the lowest latency."),
                    {QStringLiteral("Default (Mailbox)"), QStringLiteral("Fifo (vsync)"), QStringLiteral("Immediate")},
                    {QString(), QStringLiteral("Fifo"), QStringLiteral("Immediate")},
                    {}, {QStringLiteral("--present-mode"), QStringLiteral("{value}")}},
                   {QStringLiteral("resolution"), QStringLiteral("Window size"),
                    QStringLiteral("--screen-width / --screen-height. Default is 1280x720."),
                    {QStringLiteral("Default (720p)"), QStringLiteral("1080p"), QStringLiteral("1440p"), QStringLiteral("4K")},
                    {QString(), QStringLiteral("1920x1080"), QStringLiteral("2560x1440"), QStringLiteral("3840x2160")},
                    {}, {QStringLiteral("--screen-width"), QStringLiteral("{width}"), QStringLiteral("--screen-height"), QStringLiteral("{height}")}},
                   {QStringLiteral("fullscreen"), QStringLiteral("Fullscreen"),
                    QStringLiteral("--fullscreen: borderless desktop fullscreen."),
                    {QStringLiteral("Off"), QStringLiteral("On")},
                    {QString(), QStringLiteral("1")},
                    {}, {QStringLiteral("--fullscreen")}}};
    ky.stop = RunnerSpec::Stop::CloseWindow;
    ky.stopGraceMs = 10000;
    ky.embed = RunnerSpec::Embed::Docked;
    list << ky;

    return list;
}

}

// %XSEMU_RUNNER_FEED% names a JSON file that re-pins runners, for tests and the screenshot lever:
// {"fake-release": {"tag": "...", "asset": "...", "sha256": "...", "url": "file:///...", "executable": "...",
//   "launchArgs": [...], "precache": [{"args": [...], "parser": "...", "check": true, "closeStdin": true}],
//   "cacheDir": "..."}, "fake-source": {"commit": "...", "repo": "file:///...", "buildSteps": [[...]],
//   "artifacts": {"built": "in-bin"}}}
// {"keep": true} keeps the curated pin and only lifts the Windows-only limit.
// the runner a feed names as the default, so the tests can play a stand-in Core
static QByteArray& feedDefault()
{
    static QByteArray id;
    return id;
}

static void applyFeed(QList<RunnerSpec>& list)
{
    const QString path = qEnvironmentVariable("XSEMU_RUNNER_FEED");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject feed = QJsonDocument::fromJson(f.readAll()).object();
    auto strings = [](const QJsonValue& v) {
        QStringList out;
        for (const QJsonValue& s : v.toArray())
            out << s.toString();
        return out;
    };
    // an id the list lacks is a stand-in runner the tests define whole
    for (auto it = feed.begin(); it != feed.end(); ++it) {
        if (std::none_of(list.cbegin(), list.cend(), [&](const RunnerSpec& r) { return r.id == it.key(); })) {
            const QJsonObject o = it.value().toObject();
            RunnerSpec r;
            r.id = it.key();
            r.name = o.value(QLatin1String("name")).toString(it.key());
            r.repo = o.value(QLatin1String("repo")).toString(QStringLiteral("test/") + r.id);
            if (o.value(QLatin1String("protocol")).toBool()) {
                // a Core that speaks the launcher's own protocol, found through the emulator path in Settings
                r.install = RunnerSpec::Install::BuiltIn;
                r.precacheMethod = QStringLiteral("Built-in warm-up");
                r.stop = RunnerSpec::Stop::ControlPipe;
                r.embed = RunnerSpec::Embed::HostHandle;
                r.canPause = r.canOverlay = true;
            } else {
                // a pinned release; the re-pin below replaces the pin unless the entry says "keep"
                r.install = RunnerSpec::Install::ReleaseAsset;
                r.releaseTag = QStringLiteral("v1.0");
                r.assetName = r.executable = o.value(QLatin1String("executable")).toString(r.id + QStringLiteral(".exe"));
                r.assetSha256 = QString(64, QLatin1Char('0'));
                r.cacheDir = QStringLiteral("{runnerDir}/cache");
                r.stop = RunnerSpec::Stop::CloseWindow;
                r.launchArgs = strings(o.value(QLatin1String("launchArgs")));
                r.consoleOnly = o.value(QLatin1String("consoleOnly")).toString();
                const QJsonObject env = o.value(QLatin1String("environment")).toObject();
                for (auto e = env.begin(); e != env.end(); ++e)
                    r.environment << qMakePair(e.key(), e.value().toString());
            }
            if (o.value(QLatin1String("default")).toBool())
                feedDefault() = r.id.toLatin1();
            list << r;
        }
    }
    for (RunnerSpec& r : list) {
        const QJsonObject o = feed.value(r.id).toObject();
        if (o.isEmpty() || r.shipsWithLauncher())
            continue;
        r.windowsOnly = false;
        // The pre-cache is a capability, not part of the pin: a feed may correct it on a platform
        // where it differs ("precache": [] says the runner has none) even while it keeps the pin.
        if (o.contains(QLatin1String("precache"))) {
            r.precache.clear();
            for (const QJsonValue& step : o.value(QLatin1String("precache")).toArray()) {
                const QJsonObject st = step.toObject();
                r.precache << RunnerSpec::PrecacheStep{strings(st.value(QLatin1String("args"))), st.value(QLatin1String("parser")).toString(r.id),
                                                       st.value(QLatin1String("check")).toBool(),
                                                       st.value(QLatin1String("closeStdin")).toBool() ? RunnerSpec::PrecacheCancel::CloseStdin : RunnerSpec::PrecacheCancel::Kill};
            }
        }
        if (o.value(QLatin1String("keep")).toBool())
            continue; // the curated pin as it is, on any OS: a stand-in program plays the runner
        if (o.contains(QLatin1String("commit"))) {
            r.install = RunnerSpec::Install::BuildFromSource;
            r.commit = o.value(QLatin1String("commit")).toString();
            r.repo = o.value(QLatin1String("repo")).toString(r.repo);
            r.tree = o.value(QLatin1String("tree")).toString();
            r.remotes = strings(o.value(QLatin1String("remotes")));
        } else {
            r.install = RunnerSpec::Install::ReleaseAsset;
            r.releaseTag = o.value(QLatin1String("tag")).toString();
            r.assetName = o.value(QLatin1String("asset")).toString();
            r.assetSha256 = o.value(QLatin1String("sha256")).toString().toLower();
            r.assetUrl = o.value(QLatin1String("url")).toString();
        }
        r.executable = o.value(QLatin1String("executable")).toString(r.executable);
        if (o.contains(QLatin1String("launchArgs")))
            r.launchArgs = strings(o.value(QLatin1String("launchArgs")));
        r.cacheDir = o.value(QLatin1String("cacheDir")).toString(r.cacheDir);
        r.fileSha256.clear();
        r.copyFiles.clear();
        r.fetches.clear();
        r.toolchains.clear();
        r.environment.clear();
        r.options.clear();
        r.settings.clear();
        r.configFile.clear();
        r.configPaths.clear();
        if (o.contains(QLatin1String("buildSteps"))) {
            r.buildSteps.clear();
            for (const QJsonValue& step : o.value(QLatin1String("buildSteps")).toArray())
                r.buildSteps << strings(step);
        }
        if (o.contains(QLatin1String("artifacts"))) {
            r.artifacts.clear();
            const QJsonObject art = o.value(QLatin1String("artifacts")).toObject();
            for (auto it = art.begin(); it != art.end(); ++it)
                r.artifacts << qMakePair(it.key(), it.value().toString());
        }
    }
}

const QList<RunnerSpec>& curated()
{
    static const QList<RunnerSpec> list = [] {
        QList<RunnerSpec> l = build();
        applyFeed(l);
        return l;
    }();
    return list;
}

const RunnerSpec* find(const QString& id)
{
    for (const RunnerSpec& r : curated()) {
        if (r.id == id)
            return &r;
    }
    return nullptr;
}

const char* defaultRunnerId()
{
    // A player's stored choice always wins over this.
    curated();
    return feedDefault().isEmpty() ? DefaultRunner : feedDefault().constData();
}

const RunnerSpec& forGame(const RunnerSpec* chosen, const Game& game)
{
    const auto platform = game.ps5 ? RunnerSpec::Platform::Ps5 : RunnerSpec::Platform::Xbox;
    if (chosen && chosen->platform == platform)
        return *chosen;
    if (game.ps5) {
        if (const RunnerSpec* ky = find(QString::fromLatin1(KytyPS5)))
            return *ky;
    }
    return defaultSpec();
}

const RunnerSpec& defaultSpec()
{
    if (const RunnerSpec* found = find(QString::fromLatin1(defaultRunnerId())))
        return *found;
    return curated().first();
}

int windowsBuild()
{
    // tests and the screenshot lever stand in for the OS, as %XSEMU_GPU% stands in for the GPU (read
    // every time, so a test may change it; the real probe is read once)
    const QByteArray forced = qgetenv("XSEMU_WINDOWS_BUILD");
    if (!forced.isEmpty())
        return forced.toInt();
    static const int build = [] {
#ifdef Q_OS_WIN
        // GetVersionEx reports Windows 8.1 without a manifest; RtlGetVersion reports the real build
        using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
        if (const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
            if (const auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")))) {
                RTL_OSVERSIONINFOW info{};
                info.dwOSVersionInfoSize = sizeof(info);
                if (rtlGetVersion(&info) == 0)
                    return int(info.dwBuildNumber);
            }
        }
        return 0;
#else
        return 0;
#endif
    }();
    return build;
}

bool onWindows10()
{
    const int build = windowsBuild();
    return build > 0 && build < 22000;
}

bool gpuRunsMeshShaders(quint32 vendorId, const QString& gpuName)
{
    if (gpuName.isEmpty())
        return false;
    switch (vendorId) {
    case kVendorNvidia:
        // Turing and later: RTX 20xx and up (workstation RTX names too), and the GTX 16xx line.
        // GTX 10xx and older, TITAN and Quadro P are Pascal or earlier, with no mesh shaders.
        return gpuName.contains(QLatin1String("RTX"), Qt::CaseInsensitive) || gpuName.contains(QLatin1String("GTX 16"), Qt::CaseInsensitive);
    case kVendorAmd:
        // RDNA 2 and later: RX 6000/7000/9000. RX 5000 and older, RX Vega and Radeon VII are not.
        if (!gpuName.contains(QLatin1String("RX "), Qt::CaseInsensitive))
            return false;
        for (const QString& word : gpuName.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            bool digits = false;
            const uint model = word.toUInt(&digits);
            if (digits)
                return model >= 6000;
        }
        return false;
    case kVendorIntel: return gpuName.contains(QLatin1String("Arc"), Qt::CaseInsensitive);
    default: return false;
    }
}

QString vendorName(quint32 vendorId)
{
    switch (vendorId) {
    case kVendorNvidia: return QStringLiteral("NVIDIA");
    case kVendorAmd: return QStringLiteral("AMD");
    case kVendorIntel: return QStringLiteral("Intel");
    default: return {};
    }
}

}
