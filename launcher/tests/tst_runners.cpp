// Runners: the curated list, the recommendation, progress parsing, and real installs (a release
// asset over file:// with its SHA-256, and a source build from a local Git repository).
#include "AppSettings.h"
#include "DiskSpace.h"
#include "Paths.h"
#include "ProgressParsers.h"
#include "Runner.h"
#include "RunnerInstall.h"
#include "RunnerManager.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QUrl>

#include <tuple>

namespace {

constexpr quint64 kGb = 1024ULL * 1024 * 1024;

bool run(const QString& program, const QStringList& args, const QString& dir)
{
    QProcess p;
    p.setWorkingDirectory(dir);
    p.start(program, args);
    return p.waitForFinished(30000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

QString sha256(const QString& path)
{
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    f.open(QIODevice::ReadOnly);
    h.addData(&f);
    return QString::fromLatin1(h.result().toHex());
}

}

class TestRunners : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void curatedList();
    void precacheCapability();
    void bundledCoreContract();
    void parsers_data();
    void parsers();
    void installsReleaseAsset();
    void installsStandaloneExecutable();
    void reinstallKeepsPlacedRuntime();
    void copyPlacedRuntimeCoversARebuildElsewhere();
#ifdef Q_OS_LINUX
    void rejectsDownloadWriteFailure();
#endif
    void cancellingLeavesNoFailure();
    void aFailedDownloadIsRetried();
    void rejectsWrongHash();
    void buildsFromSource();
    void buildsFromSourceArchive();
    void refusesSourceArchiveWithWrongHash();
    void stepProgramsUseTheStepsPath();
    void locationPersistsAcrossRestarts();
    void moveKeepsTheInstall();
    void moveCopiesAcrossDrives();
    void rebuildThere();
    void closingDuringARebuildKeepsTheOldLocation();
    void closingAfterTheSettingsAreGoneHasNothingToRollBack();
    void refusesWhileBusy();
    void runnersFolderKeepsInstalledRunners();
    void freeSpaceWarning();
    void uninstallDeletesOffTheUiThread();
    void uninstallRefusedWhileInUse();
    void fetchFallsBackAndChecksIds();

private:
    void ensureBuilt(RunnerManager& m, const QString& id);
    void resetLocations();

    // a copy of a curated archive runner pointed at m_sourceZip, built with cmake -E copy
    RunnerSpec archiveRunner(const QString& id, const QString& sha256) const;

    QTemporaryDir m_dir;
    QString m_zip;
    QString m_sourceZip; // a source archive: README at its root, no top-level folder
    bool m_haveGit = false;
    QString m_commit;
    QString m_tree;
};

void TestRunners::initTestCase()
{
    qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());

    // a release asset: one top-level folder holding the program and a file the spec copies
    const QString pkg = m_dir.filePath(QStringLiteral("pkg/fake-1.0"));
    QVERIFY(QDir().mkpath(pkg + QStringLiteral("/native")));
    for (const QString& name : {QStringLiteral("native/engine"), QStringLiteral("runtime.dll")}) {
        QFile f(QDir(pkg).filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(name.toUtf8());
    }
    m_zip = m_dir.filePath(QStringLiteral("fake-1.0.zip"));
#ifdef Q_OS_WIN
    QVERIFY(run(QStringLiteral("tar"), {QStringLiteral("-a"), QStringLiteral("-c"), QStringLiteral("-f"), m_zip, QStringLiteral("fake-1.0")}, m_dir.filePath(QStringLiteral("pkg"))));
#else
    if (!QStandardPaths::findExecutable(QStringLiteral("unzip")).isEmpty())
        QVERIFY(run(QStringLiteral("python3"), {QStringLiteral("-c"), QStringLiteral("import shutil,sys; shutil.make_archive(sys.argv[1][:-4], 'zip', sys.argv[2], 'fake-1.0')"), m_zip, m_dir.filePath(QStringLiteral("pkg"))}, m_dir.path()));
#endif

    // a source archive as the Whiplash mirror publishes one: the tree's files at the top
    const QString archiveTree = m_dir.filePath(QStringLiteral("archive-src"));
    QVERIFY(QDir().mkpath(archiveTree));
    {
        QFile f(QDir(archiveTree).filePath(QStringLiteral("README")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("runner source from an archive\n");
        f.flush();
        QVERIFY(f.setFileTime(QDateTime(QDate(2020, 1, 1), QTime(0, 0), QTimeZone::utc()), QFileDevice::FileModificationTime));
    }
    m_sourceZip = m_dir.filePath(QStringLiteral("fake-archive-source.zip"));
#ifdef Q_OS_WIN
    QVERIFY(run(QStringLiteral("tar"), {QStringLiteral("-a"), QStringLiteral("-c"), QStringLiteral("-f"), m_sourceZip, QStringLiteral("README")}, archiveTree));
#else
    if (!QStandardPaths::findExecutable(QStringLiteral("unzip")).isEmpty())
        QVERIFY(run(QStringLiteral("python3"), {QStringLiteral("-c"), QStringLiteral("import shutil,sys; shutil.make_archive(sys.argv[1][:-4], 'zip', sys.argv[2])"), m_sourceZip, archiveTree}, m_dir.path()));
#endif

    // a source repository with one commit
    const QString repo = m_dir.filePath(QStringLiteral("repo"));
    m_haveGit = !QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty();
    if (m_haveGit) {
        QDir().mkpath(repo);
        QFile f(QDir(repo).filePath(QStringLiteral("README")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("runner source\n");
        f.close();
        const QStringList id = {QStringLiteral("-c"), QStringLiteral("user.name=t"), QStringLiteral("-c"), QStringLiteral("user.email=t@t")};
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("init"), QStringLiteral("-q")}, repo));
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("add"), QStringLiteral("README")}, repo));
        QVERIFY(run(QStringLiteral("git"), id + QStringList{QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("one")}, repo));
        QProcess p;
        p.setWorkingDirectory(repo);
        p.start(QStringLiteral("git"), {QStringLiteral("rev-parse"), QStringLiteral("HEAD")});
        QVERIFY(p.waitForFinished());
        m_commit = QString::fromLatin1(p.readAllStandardOutput()).trimmed();
        // allow fetching an unadvertised commit by SHA from this repository
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("config"), QStringLiteral("uploadpack.allowReachableSHA1InWant"), QStringLiteral("true")}, repo));
        QProcess tree;
        tree.setWorkingDirectory(repo);
        tree.start(QStringLiteral("git"), {QStringLiteral("rev-parse"), QStringLiteral("HEAD^{tree}")});
        QVERIFY(tree.waitForFinished());
        m_tree = QString::fromLatin1(tree.readAllStandardOutput()).trimmed();

        // cool_fox's three sources: one gone, one a different commit (another fork's tip), one the pin
        const QString other = m_dir.filePath(QStringLiteral("other"));
        QDir().mkpath(other);
        QFile o(QDir(other).filePath(QStringLiteral("README")));
        QVERIFY(o.open(QIODevice::WriteOnly));
        o.write("a later fork\n");
        o.close();
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("-c"), QStringLiteral("init.defaultBranch=main"), QStringLiteral("init"), QStringLiteral("-q")}, other));
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("add"), QStringLiteral("README")}, other));
        QVERIFY(run(QStringLiteral("git"), id + QStringList{QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("fork")}, other));
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("clone"), QStringLiteral("-q"), QStringLiteral("--bare"), other, m_dir.filePath(QStringLiteral("remote-fork.git"))}, m_dir.path()));
        QVERIFY(run(QStringLiteral("git"), {QStringLiteral("clone"), QStringLiteral("-q"), QStringLiteral("--bare"), repo, m_dir.filePath(QStringLiteral("remote-pin.git"))}, m_dir.path()));
    }

    // re-pin two runners at the local asset and repository before the list is first read
    // (append, not QJsonArray{QJsonArray{...}}: MSVC takes that as a copy of the inner array)
    QJsonArray buildSteps;
    buildSteps.append(QJsonArray{QStringLiteral("git"), QStringLiteral("archive"), QStringLiteral("-o"), QStringLiteral("{targetDir}/runner.tar"), QStringLiteral("HEAD")});
    QJsonObject feed;
    feed.insert(QStringLiteral("xsemu"), QJsonObject{{QStringLiteral("protocol"), true}, {QStringLiteral("default"), true}, {QStringLiteral("name"), QStringLiteral("XSEmu Core (legacy)")}});
    feed.insert(QStringLiteral("fake-release"), QJsonObject{{QStringLiteral("tag"), QStringLiteral("v1.0")},
                                                         {QStringLiteral("asset"), QStringLiteral("fake-1.0.zip")},
                                                         {QStringLiteral("sha256"), QFileInfo::exists(m_zip) ? sha256(m_zip) : QString(64, QLatin1Char('0'))},
                                                         {QStringLiteral("url"), QUrl::fromLocalFile(m_zip).toString()},
                                                         {QStringLiteral("executable"), QStringLiteral("native/engine")}});
    feed.insert(QStringLiteral("fake-release-b"), QJsonObject{{QStringLiteral("tag"), QStringLiteral("v1.0")},
                                                                {QStringLiteral("asset"), QStringLiteral("fake-1.0.zip")},
                                                                {QStringLiteral("sha256"), QString(64, QLatin1Char('a'))},
                                                                {QStringLiteral("url"), QUrl::fromLocalFile(m_zip).toString()},
                                                                {QStringLiteral("executable"), QStringLiteral("native/engine")}});
    feed.insert(QStringLiteral("fake-no-precache"), QJsonObject{{QStringLiteral("keep"), true}});
    for (const char* id : {"victory-nvidia", "fake-port", "fake-port-b", "fake-mandy", "fake-lite", "fake-hound", "fake-archive", "fake-archive-b"})
        feed.insert(QLatin1String(id), QJsonObject{{QStringLiteral("keep"), true}});
    feed.insert(QStringLiteral("fake-source"), QJsonObject{{QStringLiteral("commit"), m_commit.isEmpty() ? QString(40, QLatin1Char('0')) : m_commit},
                                                               {QStringLiteral("repo"), QUrl::fromLocalFile(repo).toString()},
                                                               {QStringLiteral("buildSteps"), buildSteps},
                                                               {QStringLiteral("artifacts"), QJsonObject{{QStringLiteral("runner.tar"), QStringLiteral("runner.tar")}}},
                                                               {QStringLiteral("executable"), QStringLiteral("runner.tar")}});
    feed.insert(QStringLiteral("fake-mirrors"), QJsonObject{{QStringLiteral("commit"), m_commit.isEmpty() ? QString(40, QLatin1Char('0')) : m_commit},
                                                        {QStringLiteral("tree"), m_tree},
                                                        {QStringLiteral("remotes"), QJsonArray{QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("remote-gone.git"))).toString(),
                                                                                               QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("remote-fork.git"))).toString(),
                                                                                               QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("remote-pin.git"))).toString()}},
                                                        {QStringLiteral("buildSteps"), buildSteps},
                                                        {QStringLiteral("artifacts"), QJsonObject{{QStringLiteral("runner.tar"), QStringLiteral("runner.tar")}}},
                                                        {QStringLiteral("executable"), QStringLiteral("runner.tar")}});
    const QString feedPath = m_dir.filePath(QStringLiteral("feed.json"));
    QFile f(feedPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(feed).toJson());
    f.close();
    qputenv("XSEMU_RUNNER_FEED", feedPath.toUtf8());
}

void TestRunners::curatedList()
{
    const QList<RunnerSpec>& list = Runners::curated();
    // the launcher's Core first, then VIctory-NVIDIA and KytyPS5; the feed adds the tests' stand-ins after them
    QCOMPARE(list.first().id, QString::fromLatin1(Runners::XSEmuCore));
    QCOMPARE(list.first().name, QStringLiteral("XSEmu Nova"));
    QVERIFY(list.first().isBundled());
    QCOMPARE(list.at(1).id, QStringLiteral("victory-nvidia"));
    QCOMPARE(list.at(2).id, QString::fromLatin1(Runners::KytyPS5));
    for (const RunnerSpec& r : list) {
        QVERIFY2(Runners::find(r.id) == &r, qPrintable(r.id));
        QVERIFY2(r.isPinned() || r.shipsWithLauncher(), qPrintable(r.id));
    }
    QCOMPARE(list.first().consoleOnly, QStringLiteral("lockhart")); // its command line always asks for a Series S

    // KytyPS5 runs PS5 games only, from its release zip, with `--game <folder>`
    const RunnerSpec* k = Runners::find(QString::fromLatin1(Runners::KytyPS5));
    QVERIFY(k);
    QCOMPARE(k->platform, RunnerSpec::Platform::Ps5);
    QCOMPARE(k->install, RunnerSpec::Install::ReleaseAsset);
    QVERIFY(k->assetName.contains(k->releaseTag)); // so the version picker can swap the tag
    const auto tokens = k->tokens(QStringLiteral("/g"), QStringLiteral("/g/eboot.bin"), QStringLiteral("T"), QStringLiteral("lockhart"), 0);
    QCOMPARE(k->runArguments(tokens, {}, QVariantMap{{QStringLiteral("resolution"), QStringLiteral("2560x1440")}}),
             (QStringList{QStringLiteral("--game"), QDir::toNativeSeparators(QStringLiteral("/g")), QStringLiteral("--screen-width"), QStringLiteral("2560"),
                          QStringLiteral("--screen-height"), QStringLiteral("1440")}));
}

// The pre-cache is a declared capability, not a name: a spec with no steps has none, and everything
// that offers or refuses a pre-cache reads these two answers rather than the runner's id.
void TestRunners::precacheCapability()
{
    const RunnerSpec* k = Runners::find(QStringLiteral("victory-nvidia"));
    QVERIFY(k);
    QVERIFY(k->supportsPrecache());

    RunnerSpec port; // a port that builds its shaders while the game runs, as the list would declare it
    port.install = RunnerSpec::Install::ReleaseAsset;
    port.id = QStringLiteral("example-port");
    port.name = QStringLiteral("Example Port");
    QVERIFY(port.precache.isEmpty());
    QVERIFY(!port.supportsPrecache());
    QCOMPARE(port.precacheUnsupportedReason(),
             QStringLiteral("Example Port has no shader pre-cache; it builds what it needs while the game runs."));
}

// The bundled XSEmu Core is the launcher's own emulator, built from core/: it ships beside the
// launcher, runs as a program of its own, and is started with VIctory-NVIDIA's command line.
void TestRunners::bundledCoreContract()
{
    const RunnerSpec* core = Runners::find(Runners::XSEmuCore);
    QVERIFY(core);
    QCOMPARE(core->install, RunnerSpec::Install::Bundled);
    QVERIFY(core->isBundled());
    QVERIFY(core->shipsWithLauncher());
    QVERIFY(!core->speaksCoreProtocol());
    QCOMPARE(core->executable, QStringLiteral("XSEmuCore.exe"));
    QCOMPARE(core->repo, QStringLiteral("zortos293/xsemu"));
    QVERIFY(core->windowsOnly);
    // its command line always asks for a Series S, so the launcher says so and writes no console choice
    QCOMPARE(core->consoleOnly, QStringLiteral("lockhart"));
    QCOMPARE(core->stop, RunnerSpec::Stop::CloseWindow);
    QCOMPARE(core->embed, RunnerSpec::Embed::Docked);
    QVERIFY(!core->canPause && !core->canOverlay);
    QCOMPARE(core->precache.size(), 1);
    QCOMPARE(core->precache.first().args, QStringList{QStringLiteral("warm")});

    // it is a file in the launcher's own folder, not something that is installed
    QCOMPARE(core->bundledProgram(), QDir(Paths::coreDir()).filePath(QStringLiteral("XSEmuCore.exe")));
    QCOMPARE(core->pinnedVersion(), QString());
    QVERIFY(!core->isPinned());

    const QString game = QDir::toNativeSeparators(QStringLiteral("C:/Games/My Dump/game_scarlett_master.exe"));
    const auto tokens = core->tokens(QStringLiteral("C:/Games/My Dump"), game, QStringLiteral("7952987A"), QStringLiteral("lockhart"), 0);
    QCOMPARE(core->runArguments(tokens, {}, {}), (QStringList{QStringLiteral("play"), game, QStringLiteral("--series-s")}));
    // its frame cap is an argument: `victory play` clears the VICTORY_* variables it was started with
    QCOMPARE(core->runArguments(tokens, {}, {{QStringLiteral("fps"), QStringLiteral("16667")}}),
             (QStringList{QStringLiteral("play"), game, QStringLiteral("--series-s"), QStringLiteral("--set"),
                          QStringLiteral("VICTORY_FRAME_INTERVAL_US=16667")}));

    qputenv("VICTORY_CONFIG", "C:/somewhere/victory.toml");
    qputenv("VICTORY_KEYS", "C:/somewhere/keys.ini");
    const QProcessEnvironment env = core->processEnvironment(tokens, {}, false, {});
    // {runnerDir} is native; the spec's "/cache" stays as written, as it does for the VIctory forks
    const QString runnerDir = QDir::toNativeSeparators(Paths::runnerDir(Runners::XSEmuCore));
    QCOMPARE(env.value(QStringLiteral("VICTORY_HOME")), runnerDir);
    QCOMPARE(env.value(QStringLiteral("VICTORY_GAME_DIR")), QDir::toNativeSeparators(QFileInfo(game).absolutePath()));
    QCOMPARE(env.value(QStringLiteral("VICTORY_CACHE_DIR")), runnerDir + QStringLiteral("/cache"));
    QCOMPARE(env.value(QStringLiteral("VICTORY_DATA_DIR")), runnerDir + QStringLiteral("/data"));
    QCOMPARE(env.value(QStringLiteral("VICTORY_PIPELINE_BOOK")), QStringLiteral("1"));
    QCOMPARE(env.value(QStringLiteral("VICTORY_HOST_WAVE")), QStringLiteral("32"));
    // play refuses keys it was not given and stops on a config file that is not there: neither is passed on
    QVERIFY(!env.contains(QStringLiteral("VICTORY_CONFIG")));
    QVERIFY(!env.contains(QStringLiteral("VICTORY_KEYS")));
    qunsetenv("VICTORY_CONFIG");
    qunsetenv("VICTORY_KEYS");

}

void TestRunners::parsers_data()
{
    QTest::addColumn<QString>("parser");
    QTest::addColumn<QString>("line");
    QTest::addColumn<qint64>("done");
    QTest::addColumn<qint64>("total");
    QTest::newRow("git") << "git" << "Receiving objects:  45% (450/1000), 1.2 MiB" << qint64(450) << qint64(1000);
    QTest::newRow("cargo bar") << "cargo" << "    Building [=====>      ] 120/300: serde" << qint64(120) << qint64(300);
    QTest::newRow("cargo step") << "cargo" << "   Compiling serde v1.0.200" << qint64(-1) << qint64(-1);
    QTest::newRow("victory shaders") << "victory-shaders" << "4000 shaders in the cache, 12 s" << qint64(4000) << qint64(-1);
    QTest::newRow("victory shaders done") << "victory-shaders" << "41906 shaders in the cache, 3 do not translate, 95 s" << qint64(41906) << qint64(41906);
    QTest::newRow("victory warm header") << "victory-warm" << "9000 pipelines known, 7000 made before (last run), 4 bad; 1996 to make, 16 processes" << qint64(0) << qint64(1996);
    QTest::newRow("victory warm tick") << "victory-warm" << "500 of 1996, 40 s" << qint64(500) << qint64(1996);
    QTest::newRow("warm-jobs tick") << "victory-warm-jobs" << "   12 s  2000 shaders" << qint64(2000) << qint64(-1);
    QTest::newRow("warm-jobs summary") << "victory-warm-jobs" << "warm         4210 translated, 3 refused; 812 compute pipelines, 0 refused; 0 omitted by ray-tracing mode; 7 s"
                                    << qint64(4210) << qint64(4210);
    // cool_fox, lines as apps/victory/src/translate.rs and warm.rs print them at f4b48ad
    QTest::newRow("victory warm used header") << "victory-warm" << "84012 pipelines known, 0 made before (3f9a0c11d2e4b5a6), 0 bad; 2104 to make, 21 processes" << qint64(0) << qint64(2104);
    QTest::newRow("victory warm used tick") << "victory-warm" << "1000 of 2104, 61 s" << qint64(1000) << qint64(2104);
    QTest::newRow("victory warm used failed") << "victory-warm" << "pipeline 17 00ff13a2c4b5d6e7aa: the compiler ended the process" << qint64(-1) << qint64(-1);
    QTest::newRow("victory warm used made") << "victory-warm"
                                       << "2101 made in 133 s (2 have no host pipeline, 1 ended their process); ms each: median 9.1, p90 30.2, p99 120.0, most 900, sum 40 s"
                                       << qint64(2101) << qint64(-1);
    QTest::newRow("generic") << "other" << "step 3/9" << qint64(3) << qint64(9);
}

void TestRunners::parsers()
{
    QFETCH(QString, parser);
    QFETCH(QString, line);
    QFETCH(qint64, done);
    QFETCH(qint64, total);
    const auto u = ProgressParsers::parse(parser, line);
    QVERIFY(u.has_value());
    QCOMPARE(u->done, done);
    QCOMPARE(u->total, total);
    QCOMPARE(ProgressParsers::parse(QStringLiteral("victory-warm"), QStringLiteral("2101 made in 133 s (2 have no host pipeline, 1 ended their process); ms each: median 9.1, p90 30.2, p99 120.0, most 900, sum 40 s"))->failed, 3);
}

void TestRunners::installsStandaloneExecutable()
{
    const QString asset = m_dir.filePath(QStringLiteral("standalone.exe"));
    QFile payload(asset);
    QVERIFY(payload.open(QIODevice::WriteOnly));
    const QByteArray bytes("fixture, not a real executable");
    QCOMPARE(payload.write(bytes), bytes.size());
    payload.close();

    RunnerSpec spec = *Runners::find(QStringLiteral("victory-nvidia"));
    spec.id = QStringLiteral("standalone-fixture");
    spec.assetName = spec.executable = QStringLiteral("standalone.exe");
    spec.assetUrl = QUrl::fromLocalFile(asset).toString();
    spec.assetSha256 = QString(64, QLatin1Char('0'));
    {
        RunnerInstall installer(spec);
        QSignalSpy done(&installer, &RunnerInstall::finished);
        installer.start();
        QVERIFY(done.count() == 1 || done.wait(30000));
        QVERIFY(!done.first().at(0).toBool());
        QVERIFY(done.first().at(1).toString().contains(QStringLiteral("pinned SHA-256")));
        QVERIFY(!QFileInfo::exists(spec.installDir()));
    }
    spec.assetSha256 = sha256(asset);
    RunnerInstall installer(spec);
    QSignalSpy done(&installer, &RunnerInstall::finished);
    installer.start();
    QVERIFY(done.count() == 1 || done.wait(30000));
    QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(1).toString()));
    QFile installed(QDir(spec.installDir()).filePath(spec.executable));
    QVERIFY(installed.open(QIODevice::ReadOnly));
    QCOMPARE(installed.readAll(), bytes);
    QFile record(QDir(spec.dataDir()).filePath(QStringLiteral("runner.json")));
    QVERIFY(record.open(QIODevice::ReadOnly));
    const auto metadata = QJsonDocument::fromJson(record.readAll()).object();
    QCOMPARE(metadata.value(QStringLiteral("executable")).toString(), spec.executable);
    QCOMPARE(metadata.value(QStringLiteral("version")).toString(), spec.releaseTag);
}

// A runner rebuilt from source or reinstalled replaces its program folder, but the Direct3D 12 runtime
// the user placed beside the program is theirs to keep: a reinstall must not send Windows 10 users back
// to the same missing-file refusal.
// The same carry-over for a runner rebuilt into another Runners folder: the old folder is deleted in
// the background once the new copy installs, so the runtime is copied across before that happens.
void TestRunners::copyPlacedRuntimeCoversARebuildElsewhere()
{
    RunnerSpec spec = *Runners::find(QStringLiteral("victory-nvidia"));
    spec.id = QStringLiteral("carry-runtime-fixture");
    spec.runtimeFile = QStringLiteral("D3D12/D3D12Core.dll");
    const QString oldDir = m_dir.filePath(QStringLiteral("carry-old"));
    const QString placed = QDir(oldDir).filePath(spec.runtimeFile);
    QVERIFY(QDir().mkpath(QFileInfo(placed).path()));
    QFile dll(placed);
    QVERIFY(dll.open(QIODevice::WriteOnly));
    dll.write("a stand-in, not Microsoft's file");
    dll.close();

    QVERIFY(QDir().mkpath(spec.installDir()));
    RunnerInstall::copyPlacedRuntime(spec, oldDir);
    const QString carried = QDir(spec.installDir()).filePath(spec.runtimeFile);
    QVERIFY(QFileInfo::exists(carried));
    QVERIFY(QFileInfo::exists(placed)); // a copy: the old program folder keeps its own for a rollback
    QVERIFY(!QFileInfo::exists(QDir(spec.installDir()).filePath(QStringLiteral("D3D12.part")))); // nothing half-copied

    // a copy that ships its own file keeps it, and the old folder stays as it was
    QVERIFY(QFile::remove(carried));
    QFile shipped(carried);
    QVERIFY(shipped.open(QIODevice::WriteOnly));
    shipped.write("the file the new build ships");
    shipped.close();
    QVERIFY(QDir().mkpath(QFileInfo(placed).path()));
    QFile old(placed);
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.write("the file the old copy had");
    old.close();
    RunnerInstall::copyPlacedRuntime(spec, oldDir);
    QVERIFY(QFileInfo::exists(carried));
    QVERIFY(QFileInfo::exists(placed));
    QDir(spec.dataDir()).removeRecursively();
}

void TestRunners::reinstallKeepsPlacedRuntime()
{
    const QString asset = m_dir.filePath(QStringLiteral("keep-runtime.exe"));
    QFile payload(asset);
    QVERIFY(payload.open(QIODevice::WriteOnly));
    QCOMPARE(payload.write("fixture, not a real executable"), 30);
    payload.close();

    RunnerSpec spec = *Runners::find(QStringLiteral("victory-nvidia"));
    spec.id = QStringLiteral("keep-runtime-fixture");
    spec.assetName = spec.executable = QStringLiteral("keep-runtime.exe");
    spec.assetUrl = QUrl::fromLocalFile(asset).toString();
    spec.assetSha256 = sha256(asset);
    spec.runtimeFile = QStringLiteral("D3D12/D3D12Core.dll");

    const QString placed = QDir(spec.installDir()).filePath(spec.runtimeFile);
    for (int pass = 0; pass < 2; ++pass) {
        RunnerInstall installer(spec);
        QSignalSpy done(&installer, &RunnerInstall::finished);
        installer.start();
        QVERIFY(done.count() == 1 || done.wait(30000));
        QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(1).toString()));
        if (pass == 0) {
            QVERIFY(QDir().mkpath(QFileInfo(placed).path()));
            QFile dll(placed);
            QVERIFY(dll.open(QIODevice::WriteOnly));
            dll.write("a stand-in, not Microsoft's file");
            dll.close();
        }
    }
    QVERIFY(QFileInfo::exists(placed));
    QVERIFY(QFileInfo::exists(QDir(spec.installDir()).filePath(spec.executable)));
    // the replaced copy is kept for a rollback, with a copy of the runtime too
    QVERIFY(QFileInfo::exists(QDir(spec.installDir() + QStringLiteral(".old")).filePath(spec.runtimeFile)));
}

#ifdef Q_OS_LINUX
void TestRunners::rejectsDownloadWriteFailure()
{
    const QString asset = m_dir.filePath(QStringLiteral("write-failure.zip"));
    QFile payload(asset);
    QVERIFY(payload.open(QIODevice::WriteOnly));
    QCOMPARE(payload.write("fixture"), 7);
    payload.close();

    RunnerSpec spec = *Runners::find(QStringLiteral("fake-release"));
    spec.id = QStringLiteral("write-failure-fixture");
    spec.assetName = QStringLiteral("write-failure.zip");
    spec.assetUrl = QUrl::fromLocalFile(asset).toString();
    spec.assetSha256 = sha256(asset);
    const QDir downloads(QDir(Paths::runnerDir(spec.id)).filePath(QStringLiteral("download")));
    QVERIFY(QDir().mkpath(downloads.path()));
    QVERIFY(QFile::link(QStringLiteral("/dev/full"), downloads.filePath(spec.assetName + QStringLiteral(".part"))));

    RunnerInstall installer(spec);
    QSignalSpy done(&installer, &RunnerInstall::finished);
    installer.start();
    QVERIFY(done.count() == 1 || done.wait(30000));
    QVERIFY(!done.first().at(0).toBool());
    QVERIFY(done.first().at(1).toString().startsWith(QStringLiteral("Cannot write")));
    QVERIFY(!downloads.exists(spec.assetName));
    QVERIFY(!QFileInfo::exists(spec.installDir()));
}
#endif

void TestRunners::installsReleaseAsset()
{
    if (!QFileInfo::exists(m_zip))
        QSKIP("no zip tool on this machine");
    RunnerManager m;
    const QString id = QStringLiteral("fake-release");
    QCOMPARE(m.status(id).state, RunnerManager::State::NotInstalled);
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QString error;
    QVERIFY2(m.install(id, &error), qPrintable(error));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installing);
    QVERIFY(!m.install(QStringLiteral("fake-release-b"), &error)); // one install at a time
    QVERIFY(done.wait(30000));
    QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
    const RunnerManager::Status s = m.status(id);
    QCOMPARE(s.state, RunnerManager::State::Installed);
    QCOMPARE(s.installedVersion, QStringLiteral("v1.0"));
    QVERIFY(QFileInfo::exists(s.executable));
    QVERIFY(m.isRunnable(id));
    QVERIFY(!QFileInfo::exists(QDir(Paths::runnerDir(id)).filePath(QStringLiteral("staging"))));

    // an older install record against the curated pin offers the update
    QFile rec(QDir(Paths::runnerDir(id)).filePath(QStringLiteral("runner.json")));
    QVERIFY(rec.open(QIODevice::ReadOnly));
    QJsonObject o = QJsonDocument::fromJson(rec.readAll()).object();
    rec.close();
    o.insert(QStringLiteral("version"), QStringLiteral("v0.9"));
    QVERIFY(rec.open(QIODevice::WriteOnly | QIODevice::Truncate));
    rec.write(QJsonDocument(o).toJson());
    rec.close();
    QCOMPARE(m.status(id).state, RunnerManager::State::UpdateAvailable);

    QSignalSpy gone(&m, &RunnerManager::uninstalled);
    QVERIFY(m.uninstall(id, &error));
    QVERIFY(gone.wait(10000));
    QVERIFY(gone.first().at(1).toBool());
    QCOMPARE(m.status(id).state, RunnerManager::State::NotInstalled);
}

void TestRunners::cancellingLeavesNoFailure()
{
    if (!QFileInfo::exists(m_zip))
        QSKIP("no zip tool on this machine");
    RunnerManager m;
    const QString id = QStringLiteral("fake-release");
    const QDir dir(Paths::runnerDir(id));
    QCOMPARE(m.status(id).state, RunnerManager::State::NotInstalled);
    for (int round = 0; round < 2; ++round) {
        QSignalSpy done(&m, &RunnerManager::installFinished);
        QString error;
        QVERIFY2(m.install(id, &error), qPrintable(error));
        QCOMPARE(m.status(id).state, RunnerManager::State::Installing);
        m.cancel();
        QVERIFY(done.count() == 1 || done.wait(10000));
        QVERIFY(!done.first().at(1).toBool());
        QCOMPARE(done.first().at(2).toString(), QStringLiteral("Cancelled."));
        // stopped, not failed: not installed, no reason to show, and nothing remembered for a restart
        const RunnerManager::Status s = m.status(id);
        QCOMPARE(s.state, RunnerManager::State::NotInstalled);
        QVERIFY2(s.error.isEmpty(), qPrintable(s.error));
        QVERIFY(!QFileInfo::exists(RunnerInstall::failurePath(id)));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("staging"))));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("runner.json"))));
        // and another attempt starts at once: cancelling does not keep the manager busy
        QVERIFY(m.busyId().isEmpty());
    }

    // the runner still installs normally afterwards
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QString error;
    QVERIFY2(m.install(id, &error), qPrintable(error));
    QVERIFY(done.wait(30000));
    QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    QSignalSpy gone(&m, &RunnerManager::uninstalled);
    QVERIFY(m.uninstall(id, &error));
    QVERIFY(gone.wait(10000));
    QVERIFY(gone.first().at(1).toBool());
}

void TestRunners::aFailedDownloadIsRetried()
{
    // a source that is not there: every attempt fails, and the last one fails the install
    RunnerSpec spec = *Runners::find(QStringLiteral("fake-release"));
    spec.id = QStringLiteral("fake-release-retried");
    spec.assetUrl = QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("missing.zip"))).toString();
    RunnerInstall install(spec);
    QSignalSpy finished(&install, &RunnerInstall::finished);
    install.start();
    QVERIFY(finished.wait(30000));
    QVERIFY(!finished.first().at(0).toBool());
    QVERIFY2(finished.first().at(1).toString().contains(QStringLiteral("failed")), qPrintable(finished.first().at(1).toString()));
    QFile log(RunnerInstall::logPath(spec.id));
    QVERIFY(log.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(log.readAll());
    QCOMPARE(text.count(QStringLiteral("GET ") + spec.downloadUrl()), RunnerInstall::kDownloadAttempts);
    QCOMPARE(text.count(QStringLiteral("trying again")), RunnerInstall::kDownloadAttempts - 1);
    QVERIFY(!QFileInfo::exists(spec.installDir()));
}

void TestRunners::rejectsWrongHash()
{
    if (!QFileInfo::exists(m_zip))
        QSKIP("no zip tool on this machine");
    RunnerManager m;
    const QString id = QStringLiteral("fake-release-b");
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QVERIFY(m.install(id));
    QVERIFY(done.wait(30000));
    QVERIFY(!done.first().at(1).toBool());
    QVERIFY(done.first().at(2).toString().contains(QStringLiteral("SHA-256")));
    const RunnerManager::Status s = m.status(id);
    QCOMPARE(s.state, RunnerManager::State::Failed);
    QVERIFY(s.executable.isEmpty());
    QVERIFY(!QFileInfo::exists(Runners::find(id)->installDir()));
    QVERIFY(QFileInfo::exists(m.installLogPath(id)));
    // a download whose bytes are not the pinned ones is not retried: the SHA-256 is the answer
    QFile log(m.installLogPath(id));
    QVERIFY(log.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(log.readAll()).count(QStringLiteral("GET ")), 1);

    // a restart still says Failed, with the reason, never Not installed
    RunnerManager restarted;
    QCOMPARE(restarted.status(id).state, RunnerManager::State::Failed);
    QVERIFY(restarted.status(id).error.contains(QStringLiteral("SHA-256")));
}

void TestRunners::buildsFromSource()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    RunnerManager m;
    const QString id = QStringLiteral("fake-source");
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QVERIFY(m.install(id));
    QVERIFY(done.wait(60000));
    QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
    const RunnerManager::Status s = m.status(id);
    QCOMPARE(s.state, RunnerManager::State::Installed);
    QCOMPARE(s.installedVersion, m_commit.left(7));
    QCOMPARE(QDir::cleanPath(QFileInfo(s.executable).absolutePath()), QDir::cleanPath(Runners::find(id)->installDir()));
    QVERIFY(QFileInfo(s.executable).size() > 0);
}

RunnerSpec TestRunners::archiveRunner(const QString& id, const QString& sha256) const
{
    RunnerSpec spec = *Runners::find(id);
    spec.install = RunnerSpec::Install::BuildFromSource;
    spec.assetName = QFileInfo(m_sourceZip).fileName();
    spec.commit.clear();
    spec.assetUrl = QUrl::fromLocalFile(m_sourceZip).toString();
    spec.assetSha256 = sha256;
    spec.toolchains.clear();
    spec.buildSteps = {{QStringLiteral("cmake"), QStringLiteral("-E"), QStringLiteral("copy"), QStringLiteral("README"), QStringLiteral("{targetDir}/runner.txt")}};
    spec.artifacts = {{QStringLiteral("runner.txt"), QStringLiteral("runner.txt")}};
    spec.executable = QStringLiteral("runner.txt");
    return spec;
}

// A source archive is downloaded, checked against its SHA-256, unpacked afresh and built in its root.
void TestRunners::buildsFromSourceArchive()
{
    if (!QFileInfo::exists(m_sourceZip))
        QSKIP("no zip tool on this machine");
    const RunnerSpec spec = archiveRunner(QStringLiteral("fake-archive"), sha256(m_sourceZip));
    // a file a previous build left in the source folder does not survive the next unpack
    QVERIFY(QDir().mkpath(spec.checkoutDir()));
    QFile stale(QDir(spec.checkoutDir()).filePath(QStringLiteral("stale.rs")));
    QVERIFY(stale.open(QIODevice::WriteOnly));
    stale.close();
    RunnerInstall install(spec);
    QSignalSpy done(&install, &RunnerInstall::finished);
    install.start();
    QVERIFY(done.wait(60000));
    QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(1).toString()));
    const QFileInfo readme(QDir(spec.checkoutDir()).filePath(QStringLiteral("README")));
    QVERIFY(readme.exists());
    // dated when unpacked, not 2020 as in the archive, so cargo rebuilds an older archive's crates
    QVERIFY(readme.lastModified().secsTo(QDateTime::currentDateTime()) < 3600);
    QVERIFY(!QFileInfo::exists(stale.fileName()));
    QFile built(QDir(spec.installDir()).filePath(QStringLiteral("runner.txt")));
    QVERIFY(built.open(QIODevice::ReadOnly));
    QCOMPARE(built.readAll(), QByteArray("runner source from an archive\n"));
    RunnerManager m;
    QCOMPARE(m.status(spec.id).installedVersion, spec.pinnedVersion());
}

// An archive whose bytes are not the pinned ones is deleted before anything is unpacked or built.
void TestRunners::refusesSourceArchiveWithWrongHash()
{
    if (!QFileInfo::exists(m_sourceZip))
        QSKIP("no zip tool on this machine");
    const RunnerSpec spec = archiveRunner(QStringLiteral("fake-archive-b"), QString(64, QLatin1Char('b')));
    RunnerInstall install(spec);
    QSignalSpy done(&install, &RunnerInstall::finished);
    install.start();
    QVERIFY(done.wait(30000));
    QVERIFY(!done.first().at(0).toBool());
    QVERIFY2(done.first().at(1).toString().contains(QStringLiteral("SHA-256")), qPrintable(done.first().at(1).toString()));
    QVERIFY(!QFileInfo::exists(QDir(spec.dataDir()).filePath(QStringLiteral("download/") + spec.assetName)));
    QVERIFY(!QFileInfo::exists(QDir(spec.dataDir()).filePath(QStringLiteral("download/") + spec.assetName + QStringLiteral(".part"))));
    QVERIFY(!QFileInfo::exists(QDir(spec.checkoutDir()).filePath(QStringLiteral("README"))));
    QVERIFY(!QFileInfo::exists(QDir(spec.targetDir()).filePath(QStringLiteral("runner.txt"))));
    QVERIFY(!QFileInfo::exists(spec.installDir()));
    QFile log(RunnerInstall::logPath(spec.id));
    QVERIFY(log.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(log.readAll());
    QCOMPARE(text.count(QStringLiteral("GET ")), 1);
    QVERIFY2(!text.contains(QStringLiteral("== Unpacking")) && !text.contains(QStringLiteral("== Building")), qPrintable(text));
    QCOMPARE(RunnerManager().status(spec.id).state, RunnerManager::State::Failed);
}

void TestRunners::fetchFallsBackAndChecksIds()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    resetLocations();
    const QString id = QStringLiteral("fake-mirrors");
    const RunnerSpec* spec = Runners::find(id);
    QCOMPARE(spec->fetchUrls().size(), 3);
    RunnerManager m;
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QString error;
    QVERIFY2(m.install(id, &error), qPrintable(error));
    QVERIFY(done.wait(60000));
    QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    QFile log(m.installLogPath(id));
    QVERIFY(log.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(log.readAll());
    // the first source is gone, the second has another commit and is refused, the third is the pin
    QVERIFY2(text.contains(QStringLiteral("Could not fetch from ") + spec->fetchUrls().at(0)), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("Refused %1: it has commit ").arg(spec->fetchUrls().at(1))), qPrintable(text));
    QVERIFY2(!text.contains(QStringLiteral("Refused ") + spec->fetchUrls().at(2)), qPrintable(text));
    QProcess head;
    head.setWorkingDirectory(spec->checkoutDir());
    head.start(QStringLiteral("git"), {QStringLiteral("rev-parse"), QStringLiteral("HEAD"), QStringLiteral("HEAD^{tree}")});
    QVERIFY(head.waitForFinished());
    QCOMPARE(QString::fromLatin1(head.readAllStandardOutput()).simplified().split(QLatin1Char(' ')), (QStringList{m_commit, m_tree}));

    // the pinned commit with a tree other than the pinned one is refused at every source
    RunnerSpec wrongTree = *spec;
    wrongTree.id = QStringLiteral("fake-mirrors-wrong-tree");
    wrongTree.tree = QString(40, QLatin1Char('e'));
    RunnerInstall install(wrongTree);
    QSignalSpy finished(&install, &RunnerInstall::finished);
    install.start();
    QVERIFY(finished.wait(60000));
    QVERIFY(!finished.first().at(0).toBool());
    const QString why = finished.first().at(1).toString();
    QVERIFY2(why.startsWith(QStringLiteral("No source had fake-mirrors %1").arg(m_commit.left(7))), qPrintable(why));
    QVERIFY2(why.contains(QStringLiteral("has tree %1, not %2").arg(m_tree, wrongTree.tree)), qPrintable(why));
    QVERIFY(!QFileInfo::exists(wrongTree.installDir()));
}

QTEST_GUILESS_MAIN(TestRunners)
void TestRunners::stepProgramsUseTheStepsPath()
{
    // a cargo the install bootstrapped is on the step's PATH only, never on the launcher's
    QTemporaryDir dir;
    const QString bin = QDir(dir.path()).filePath(QStringLiteral("cargo/bin"));
    QVERIFY(QDir().mkpath(bin));
#ifdef Q_OS_WIN
    const QString cargo = QDir(bin).filePath(QStringLiteral("xsemu-test-cargo.exe"));
#else
    const QString cargo = QDir(bin).filePath(QStringLiteral("xsemu-test-cargo"));
#endif
    QFile f(cargo);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("#!/bin/sh\n");
    f.close();
    f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
    QProcessEnvironment env;
    env.insert(QStringLiteral("PATH"), QDir::toNativeSeparators(bin));
    QCOMPARE(QFileInfo(RunnerInstall::resolveProgram(QStringLiteral("xsemu-test-cargo"), env)).canonicalFilePath(), QFileInfo(cargo).canonicalFilePath());
    QCOMPARE(RunnerInstall::resolveProgram(QStringLiteral("xsemu-test-missing"), env), QStringLiteral("xsemu-test-missing"));
    QCOMPARE(RunnerInstall::resolveProgram(cargo, {}), cargo);
}

void TestRunners::resetLocations()
{
    Paths::setRunnersFolder({});
    Paths::setRunnerLocations({});
}

void TestRunners::ensureBuilt(RunnerManager& m, const QString& id)
{
    if (m.status(id).state == RunnerManager::State::Installed)
        return;
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QString error;
    QVERIFY2(m.install(id, &error), qPrintable(error));
    QVERIFY(done.wait(60000));
    QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
}

void TestRunners::locationPersistsAcrossRestarts()
{
    QTemporaryDir dir;
    const QString ini = dir.filePath(QStringLiteral("settings.ini"));
    const QString elsewhere = dir.filePath(QStringLiteral("D/Games"));
    const QString id = QStringLiteral("fake-release-b");
    {
        AppSettings settings(ini);
        RunnerManager m;
        m.setSettings(&settings);
        QCOMPARE(m.location(id), Paths::runnersDir());
        QSignalSpy moved(&m, &RunnerManager::relocated); // its failed install's log and record come along
        QString error;
        QVERIFY2(m.relocate(id, elsewhere, RunnerManager::Relocation::Move, &error), qPrintable(error));
        QVERIFY(moved.count() == 1 || moved.wait(30000));
        QVERIFY2(moved.first().at(1).toBool(), qPrintable(moved.first().at(2).toString()));
        QCOMPARE(Paths::runnerDir(id), QDir(elsewhere).filePath(id));
        QCOMPARE(m.status(id).state, RunnerManager::State::Failed);
    }
    resetLocations();
    QCOMPARE(Paths::runnerDir(id), QDir(Paths::runnersDir()).filePath(id));

    AppSettings settings(ini);
    RunnerManager m;
    m.setSettings(&settings);
    QCOMPARE(m.location(id), QDir::cleanPath(elsewhere));
    const RunnerSpec* spec = Runners::find(id);
    QCOMPARE(spec->dataDir(), QDir(elsewhere).filePath(id));
    QCOMPARE(spec->installDir(), QDir(elsewhere).filePath(id + QStringLiteral("/app")));
    QCOMPARE(m.status(id).state, RunnerManager::State::Failed);
    QSignalSpy moved(&m, &RunnerManager::relocated);
    QVERIFY(m.relocate(id, Paths::runnersDir(), RunnerManager::Relocation::Move));
    QVERIFY(moved.count() == 1 || moved.wait(30000));
    QVERIFY(settings.runnerLocations().isEmpty()); // back in the Runners folder: nothing to remember
    resetLocations();
}

void TestRunners::moveKeepsTheInstall()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    QTemporaryDir dir;
    const QString ini = dir.filePath(QStringLiteral("settings.ini"));
    const QString elsewhere = dir.filePath(QStringLiteral("E/runners"));
    const QString id = QStringLiteral("fake-source");
    const RunnerSpec* spec = Runners::find(id);
    {
        AppSettings settings(ini);
        RunnerManager m;
        m.setSettings(&settings);
        ensureBuilt(m, id);
        const QString oldDir = spec->dataDir();
        QSignalSpy moved(&m, &RunnerManager::relocated);
        QString error;
        QVERIFY2(m.relocate(id, elsewhere, RunnerManager::Relocation::Move, &error), qPrintable(error));
        QVERIFY(moved.count() == 1 || moved.wait(30000));
        QVERIFY2(moved.first().at(1).toBool(), qPrintable(moved.first().at(2).toString()));

        const RunnerManager::Status s = m.status(id);
        QCOMPARE(s.state, RunnerManager::State::Installed);
        QCOMPARE(s.installedVersion, m_commit.left(7));
        QCOMPARE(s.executable, QDir(elsewhere).filePath(id + QStringLiteral("/bin/runner.tar")));
        QVERIFY(QFileInfo(s.executable).size() > 0);
        QVERIFY(m.isRunnable(id));
        QVERIFY(!QFileInfo::exists(oldDir));
        QVERIFY(QFileInfo::exists(QDir(elsewhere).filePath(id + QStringLiteral("/s/README"))));

        // what a launch gets: every token and the cache follow the new folder
        const auto tokens = spec->tokens(QStringLiteral("/g"), QStringLiteral("/g/Game.exe"), QStringLiteral("T"), QStringLiteral("lockhart"), 0);
        const auto token = [&tokens](const char* name) {
            for (const auto& [k, v] : tokens)
                if (k == QLatin1String(name))
                    return QDir::fromNativeSeparators(v);
            return QString();
        };
        QCOMPARE(token("runnerDir"), QDir(elsewhere).filePath(id));
        QCOMPARE(token("installDir"), QDir(elsewhere).filePath(id + QStringLiteral("/bin")));
        QCOMPARE(RunnerSpec::expand(QStringLiteral("{runnerDir}/data/victory.toml"), tokens), QDir::toNativeSeparators(QDir(elsewhere).filePath(id)) + QStringLiteral("/data/victory.toml"));
        QCOMPARE(QDir::fromNativeSeparators(spec->resolvedCacheDir()), QDir(elsewhere).filePath(id + QStringLiteral("/cache")));
        QCOMPARE(QDir::fromNativeSeparators(m.cachePath(id)), QDir(elsewhere).filePath(id + QStringLiteral("/cache")));
    }
    resetLocations();

    // a restart: the install is found where it went
    AppSettings settings(ini);
    RunnerManager m;
    m.setSettings(&settings);
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    QCOMPARE(m.status(id).executable, QDir(elsewhere).filePath(id + QStringLiteral("/bin/runner.tar")));

    // and back, so the tests after this one find it in the Runners folder
    QSignalSpy moved(&m, &RunnerManager::relocated);
    QVERIFY(m.relocate(id, Paths::runnersDir(), RunnerManager::Relocation::Move));
    QVERIFY(moved.count() == 1 || moved.wait(30000));
    QVERIFY(moved.first().at(1).toBool());
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    resetLocations();
}

void TestRunners::moveCopiesAcrossDrives()
{
    QTemporaryDir dir;
    const QString from = dir.filePath(QStringLiteral("C/runners/fake-source"));
    const QString to = dir.filePath(QStringLiteral("D/runners/fake-source"));
    QVERIFY(QDir().mkpath(from + QStringLiteral("/bin")));
    QVERIFY(QDir().mkpath(from + QStringLiteral("/t/x86_64-pc-windows-msvc/release")));
    QVERIFY(QDir().mkpath(from + QStringLiteral("/t/release/incremental"))); // empty folders come along too
    for (const auto& [path, size] : {qMakePair(QStringLiteral("bin/victory.exe"), 4096), qMakePair(QStringLiteral("runner.json"), 120),
                                     qMakePair(QStringLiteral("t/x86_64-pc-windows-msvc/release/victory-warm.exe"), 70000)}) {
        QFile f(QDir(from).filePath(path));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(size, 'x'));
    }
    qint64 last = -1;
    qint64 total = -1;
    QString error;
    QString note;
    QVERIFY2(RunnerManager::moveFolder(from, to, QStringLiteral("bin/victory.exe"), &error, &note,
                                       [&](qint64 d, qint64 t) {
                                           last = d;
                                           total = t;
                                       },
                                       false),
             qPrintable(error));
    QVERIFY(note.isEmpty());
    QCOMPARE(total, qint64(4096 + 120 + 70000));
    QCOMPARE(last, total);
    QVERIFY(!QFileInfo::exists(from));
    QCOMPARE(QFileInfo(QDir(to).filePath(QStringLiteral("bin/victory.exe"))).size(), qint64(4096));
    QCOMPARE(QFileInfo(QDir(to).filePath(QStringLiteral("t/x86_64-pc-windows-msvc/release/victory-warm.exe"))).size(), qint64(70000));
    QVERIFY(QFileInfo(QDir(to).filePath(QStringLiteral("t/release/incremental"))).isDir());

    // a missing source fails and leaves nothing half-copied behind
    QVERIFY(!RunnerManager::moveFolder(dir.filePath(QStringLiteral("nothing")), dir.filePath(QStringLiteral("D/x")), QStringLiteral("bin/victory.exe"), &error, &note, {}, false));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("D/x"))));
}

void TestRunners::rebuildThere()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    RunnerManager m;
    m.setSettings(&settings);
    const QString id = QStringLiteral("fake-source");
    ensureBuilt(m, id);
    const QString oldDir = Runners::find(id)->dataDir();
    const QString elsewhere = dir.filePath(QStringLiteral("F"));
    QSignalSpy done(&m, &RunnerManager::installFinished);
    QString error;
    QVERIFY2(m.relocate(id, elsewhere, RunnerManager::Relocation::Rebuild, &error), qPrintable(error));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installing);
    QVERIFY(done.wait(60000));
    QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    QCOMPARE(m.status(id).executable, QDir(elsewhere).filePath(id + QStringLiteral("/bin/runner.tar")));
    QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(oldDir), 10000);
    QCOMPARE(settings.runnerLocations().value(id), QDir::cleanPath(elsewhere));
    QSignalSpy gone(&m, &RunnerManager::uninstalled);
    QVERIFY(m.uninstall(id));
    QVERIFY(gone.wait(10000));
    QVERIFY(m.relocate(id, Paths::runnersDir(), RunnerManager::Relocation::Move));
    resetLocations();
}

void TestRunners::closingDuringARebuildKeepsTheOldLocation()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    const QString id = QStringLiteral("fake-source");
    const QString elsewhere = dir.filePath(QStringLiteral("I"));
    {
        RunnerManager m;
        m.setSettings(&settings);
        ensureBuilt(m, id);
        QString error;
        QVERIFY2(m.relocate(id, elsewhere, RunnerManager::Relocation::Rebuild, &error), qPrintable(error));
        // a rebuild writes the new folder down before it builds; the launcher closes while it builds
        QCOMPARE(settings.runnerLocations().value(id), QDir::cleanPath(elsewhere));
    }
    // the build never finished, so the copy that works is the old one and the settings point there again
    QVERIFY2(settings.runnerLocations().value(id).isEmpty(), qPrintable(settings.runnerLocations().value(id)));
    RunnerManager m;
    m.setSettings(&settings);
    QCOMPARE(Runners::find(id)->dataDir(), QDir(Paths::runnersDir()).filePath(id));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    QVERIFY(m.isRunnable(id));
    resetLocations();
}

/// The destructor rolls a move-and-rebuild back through the settings. `Services` owns both and today
/// declares the settings first, but nothing in either class requires that: with the settings destroyed
/// first the manager must find nothing to roll back rather than reach into a dead object.
void TestRunners::closingAfterTheSettingsAreGoneHasNothingToRollBack()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    QTemporaryDir dir;
    const QString id = QStringLiteral("fake-source");
    const QString elsewhere = dir.filePath(QStringLiteral("I"));
    auto* settings = new AppSettings(dir.filePath(QStringLiteral("settings.ini")));
    auto* manager = new RunnerManager;
    manager->setSettings(settings);
    ensureBuilt(*manager, id);
    QString error;
    QVERIFY2(manager->relocate(id, elsewhere, RunnerManager::Relocation::Rebuild, &error), qPrintable(error));
    delete settings;
    delete manager;
    resetLocations();
}

void TestRunners::refusesWhileBusy()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    RunnerManager m;
    m.setSettings(&settings);
    const QString id = QStringLiteral("fake-source");
    const QString elsewhere = dir.filePath(QStringLiteral("G"));

    // a game or a pre-cache running with it (EmulatorController, WarmupController through Services)
    m.setInUseCheck([id](const QString& which) { return which == id ? QStringLiteral("VIctory (DexNom) is running Signal Garden; stop the game first.") : QString(); });
    QString error;
    QVERIFY(!m.relocate(id, elsewhere, RunnerManager::Relocation::Move, &error));
    QCOMPARE(error, QStringLiteral("VIctory (DexNom) is running Signal Garden; stop the game first."));
    QVERIFY(m.relocate(QStringLiteral("fake-release"), elsewhere, RunnerManager::Relocation::Move, &error)); // another runner is free
    QVERIFY(m.relocate(QStringLiteral("fake-release"), Paths::runnersDir(), RunnerManager::Relocation::Move, &error));
    m.setInUseCheck({});

    // installing or building
    if (m_haveGit) {
        QSignalSpy done(&m, &RunnerManager::installFinished);
        QVERIFY(m.install(id));
        QVERIFY(!m.relocate(id, elsewhere, RunnerManager::Relocation::Move, &error));
        QVERIFY2(error.contains(QStringLiteral("is building")), qPrintable(error));
        QVERIFY(!m.relocate(id, elsewhere, RunnerManager::Relocation::Rebuild, &error));
        const QByteArray env = qgetenv("XSEMU_RUNNERS_DIR");
        qunsetenv("XSEMU_RUNNERS_DIR");
        QVERIFY(!m.setRunnersFolder(elsewhere, &error)); // it bootstraps into the Runners folder
        qputenv("XSEMU_RUNNERS_DIR", env);
        QVERIFY2(error.contains(QStringLiteral("installing")), qPrintable(error));
        QVERIFY(done.wait(60000));
        QVERIFY(m.relocate(id, elsewhere, RunnerManager::Relocation::Move, &error));
        QVERIFY(m.busyReason(id).isEmpty() || m.status(id).state == RunnerManager::State::Moving);
        QSignalSpy moved(&m, &RunnerManager::relocated);
        if (m.status(id).state == RunnerManager::State::Moving) {
            QVERIFY(!m.install(id, &error)); // and while it moves
            QVERIFY2(error.contains(QStringLiteral("being moved")), qPrintable(error));
            QVERIFY(!m.uninstall(id, &error));
            QVERIFY(moved.wait(30000));
        }
        QVERIFY(m.relocate(id, Paths::runnersDir(), RunnerManager::Relocation::Move, &error));
        QTRY_COMPARE_WITH_TIMEOUT(m.status(id).state, RunnerManager::State::Installed, 30000);
    }

    // a folder that already has one, or its own folder
    QVERIFY(QDir().mkpath(QDir(elsewhere).filePath(id + QStringLiteral("/stuff"))));
    QVERIFY(!m.relocate(id, elsewhere, RunnerManager::Relocation::Move, &error));
    QVERIFY2(error.contains(QStringLiteral("already has")), qPrintable(error));
    QVERIFY(!m.relocate(id, Runners::find(id)->dataDir(), RunnerManager::Relocation::Move, &error));
    QVERIFY(!m.relocate(QStringLiteral("xsemu"), elsewhere, RunnerManager::Relocation::Move, &error));
    resetLocations();
}

void TestRunners::runnersFolderKeepsInstalledRunners()
{
    QTemporaryDir dir;
    const QByteArray env = qgetenv("XSEMU_RUNNERS_DIR");
    qunsetenv("XSEMU_RUNNERS_DIR");
    const QString ini = dir.filePath(QStringLiteral("settings.ini"));
    const QString a = dir.filePath(QStringLiteral("A"));
    const QString b = dir.filePath(QStringLiteral("B"));
    {
        AppSettings settings(ini);
        settings.setRunnersFolder(a);
        RunnerManager m;
        m.setSettings(&settings);
        QCOMPARE(Paths::runnersDir(), QDir::cleanPath(a));
        // one installed runner in A
        const RunnerSpec* k = Runners::find(QStringLiteral("fake-release"));
        QVERIFY(QDir().mkpath(QDir(k->installDir()).filePath(QStringLiteral("native"))));
        QFile exe(QDir(k->installDir()).filePath(k->executable));
        QVERIFY(exe.open(QIODevice::WriteOnly));
        exe.write("engine");
        exe.close();
        QFile rec(QDir(k->dataDir()).filePath(QStringLiteral("runner.json")));
        QVERIFY(rec.open(QIODevice::WriteOnly));
        rec.write(QJsonDocument(QJsonObject{{QStringLiteral("id"), k->id}, {QStringLiteral("version"), k->pinnedVersion()}, {QStringLiteral("executable"), k->executable}}).toJson());
        rec.close();
        QCOMPARE(m.status(k->id).state, RunnerManager::State::Installed);

        QString error;
        QVERIFY2(m.setRunnersFolder(b, &error), qPrintable(error));
        QCOMPARE(Paths::runnersDir(), QDir::cleanPath(b));
        QCOMPARE(m.status(k->id).state, RunnerManager::State::Installed); // it stayed in A
        QCOMPARE(k->dataDir(), QDir(a).filePath(k->id));
        QCOMPARE(Runners::find(QStringLiteral("fake-source"))->dataDir(), QDir(b).filePath(QStringLiteral("fake-source")));
    }
    resetLocations();
    {
        AppSettings settings(ini);
        RunnerManager m;
        m.setSettings(&settings);
        QCOMPARE(Paths::runnersDir(), QDir::cleanPath(b));
        QCOMPARE(m.status(QStringLiteral("fake-release")).state, RunnerManager::State::Installed);
        QCOMPARE(Runners::find(QStringLiteral("fake-release"))->dataDir(), QDir(a).filePath(QStringLiteral("fake-release")));
        QVERIFY(m.setRunnersFolder({}));
        QCOMPARE(Paths::runnersDir(), Paths::defaultRunnersDir());
        QVERIFY(settings.runnersFolder().isEmpty());
    }
    resetLocations();
    qputenv("XSEMU_RUNNERS_DIR", env);
    {
        AppSettings settings(ini);
        RunnerManager m;
        m.setSettings(&settings);
        QString error;
        QVERIFY(!m.setRunnersFolder(b, &error)); // the environment wins
        QVERIFY(error.contains(QStringLiteral("XSEMU_RUNNERS_DIR")));
    }
    resetLocations();
}

void TestRunners::freeSpaceWarning()
{
    constexpr qint64 gb = 1024LL * 1024 * 1024;
    QString asked;
    DiskSpace::setFreeBytesFunction([&asked](const QString& path) {
        asked = path;
        return 5 * gb;
    });
    DiskSpace::Check c = DiskSpace::checkRunnerFolder(m_dir.filePath(QStringLiteral("not/made/yet")));
    QCOMPARE(asked, m_dir.filePath(QStringLiteral("not/made/yet")));
    QVERIFY(c.low);
    QCOMPARE(c.freeBytes, 5 * gb);
    QVERIFY2(c.text.startsWith(QStringLiteral("Only 5.0 GB free")) && c.text.contains(QStringLiteral("20.0 GB")), qPrintable(c.text));
    DiskSpace::setFreeBytesFunction([](const QString&) { return DiskSpace::kRunnerLowBytes; });
    c = DiskSpace::checkRunnerFolder(m_dir.path());
    QVERIFY(!c.low);
    QVERIFY2(c.text.endsWith(QStringLiteral(" free on ") + c.drive), qPrintable(c.text));
    DiskSpace::setFreeBytesFunction([](const QString&) { return DiskSpace::kRunnerLowBytes - 1; });
    QVERIFY(DiskSpace::checkRunnerFolder(m_dir.path()).low);
    DiskSpace::setFreeBytesFunction([](const QString&) { return qint64(-1); });
    c = DiskSpace::checkRunnerFolder(m_dir.path());
    QVERIFY(!c.low);
    QVERIFY(c.text.contains(QStringLiteral("unknown")));
    DiskSpace::setFreeBytesFunction(nullptr);
    QVERIFY(DiskSpace::freeBytes(m_dir.filePath(QStringLiteral("not/made/yet"))) > 0); // the real drive, from the nearest folder that exists
}

void TestRunners::uninstallDeletesOffTheUiThread()
{
    if (!m_haveGit)
        QSKIP("git is not installed");
    RunnerManager m;
    const QString id = QStringLiteral("fake-source");
    ensureBuilt(m, id);
    const QString dir = Runners::find(id)->dataDir();
    QVERIFY(QFileInfo::exists(QDir(dir).filePath(QStringLiteral("t"))));
    QSignalSpy gone(&m, &RunnerManager::uninstalled);
    QString error;
    QVERIFY2(m.uninstall(id, &error), qPrintable(error));
    // the delete runs on a worker; until it lands the runner is Uninstalling and nothing else may start
    QCOMPARE(m.status(id).state, RunnerManager::State::Uninstalling);
    QVERIFY(!m.isRunnable(id));
    QVERIFY(!m.install(id, &error));
    QVERIFY2(error.contains(QStringLiteral("being uninstalled")), qPrintable(error));
    QVERIFY(!m.uninstall(id, &error));
    QVERIFY(!m.relocate(id, m_dir.filePath(QStringLiteral("H")), RunnerManager::Relocation::Move, &error));
    QVERIFY(gone.wait(10000));
    QCOMPARE(gone.first().at(0).toString(), id);
    QVERIFY2(gone.first().at(1).toBool(), qPrintable(gone.first().at(2).toString()));
    QCOMPARE(m.status(id).state, RunnerManager::State::NotInstalled);
    QVERIFY(!QFileInfo::exists(dir));
    QVERIFY(m.busyReason(id).isEmpty());
}

void TestRunners::uninstallRefusedWhileInUse()
{
    RunnerManager m;
    const QString id = QStringLiteral("fake-release");
    const RunnerSpec* k = Runners::find(id);
    QVERIFY(QDir().mkpath(QDir(k->installDir()).filePath(QStringLiteral("native"))));
    QFile exe(QDir(k->installDir()).filePath(k->executable));
    QVERIFY(exe.open(QIODevice::WriteOnly));
    exe.write("engine");
    exe.close();
    QFile rec(QDir(k->dataDir()).filePath(QStringLiteral("runner.json")));
    QVERIFY(rec.open(QIODevice::WriteOnly));
    rec.write(QJsonDocument(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("version"), k->pinnedVersion()}, {QStringLiteral("executable"), k->executable}}).toJson());
    rec.close();
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);

    m.setInUseCheck([id](const QString& which) { return which == id ? QStringLiteral("Kelvaroq is running Signal Garden; stop the game first.") : QString(); });
    QString error;
    QVERIFY(!m.uninstall(id, &error));
    QCOMPARE(error, QStringLiteral("Kelvaroq is running Signal Garden; stop the game first."));
    QCOMPARE(m.status(id).state, RunnerManager::State::Installed);
    QVERIFY(QFileInfo::exists(rec.fileName()));

    m.setInUseCheck({});
    QSignalSpy gone(&m, &RunnerManager::uninstalled);
    QVERIFY(m.uninstall(id, &error));
    QVERIFY(gone.wait(10000));
    QCOMPARE(m.status(id).state, RunnerManager::State::NotInstalled);
}

#include "tst_runners.moc"
