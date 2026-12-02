#include "app/Services.h"
#include "core/CustomRunner.h"
#include "core/DevFixtures.h"
#include "core/Paths.h"
#include "pages/FirstLaunchPage.h"
#include "widgets/Badge.h"
#include "widgets/Button.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRadioButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <algorithm>

namespace {

Button* action(QWidget& w, const QString& text)
{
    for (Button* button : w.findChildren<Button*>()) {
        if (button->isVisible() && button->text() == text)
            return button;
    }
    return nullptr;
}

QRadioButton* runner(QWidget& w, const QString& id)
{
    return w.findChild<QRadioButton*>(QStringLiteral("quickStartRunner-") + id);
}

bool click(QWidget& w, const QString& text)
{
    Button* button = action(w, text);
    if (!button || !button->isEnabled())
        return false;
    button->click();
    return true;
}

}

class TestQuickStart : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void installOnlyAfterConfirmationAndSaveOnlyToChosenGame();
    void aFailureInsideTheStartDoesNotStrandTheRunnerStep();
    void canFinishWithoutAGame();
    void keepsSetupRowsWhenCustomRunnerIsAddedAfterSetup();

private:
    QTemporaryDir m_dir;
};

void TestQuickStart::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("XCL_DXIL_CACHE", m_dir.filePath(QStringLiteral("dxil")).toUtf8());
    qputenv("XSEMU_GPU", "10de:NVIDIA fixture");
    Theme::instance().install(*qApp);
    QVERIFY(DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), m_dir.filePath(QStringLiteral("games"))));
    const QByteArray payload("Not a program; this fixture must never run.");
    QFile asset(m_dir.filePath(QStringLiteral("fixture.exe")));
    QVERIFY(asset.open(QIODevice::WriteOnly));
    QCOMPARE(asset.write(payload), payload.size());
    asset.close();
    const auto pin = [&](const QString& hash) {
        return QJsonObject{{QStringLiteral("tag"), QStringLiteral("v-fixture")},
                           {QStringLiteral("asset"), QStringLiteral("fixture.exe")},
                           {QStringLiteral("sha256"), hash},
                           {QStringLiteral("url"), QUrl::fromLocalFile(asset.fileName()).toString()},
                           {QStringLiteral("executable"), QStringLiteral("fixture.exe")}};
    };
    QFile feed(m_dir.filePath(QStringLiteral("feed.json")));
    QVERIFY(feed.open(QIODevice::WriteOnly));
    feed.write(QJsonDocument(QJsonObject{
        {QStringLiteral("xsemu"), QJsonObject{{QStringLiteral("protocol"), true}, {QStringLiteral("default"), true}, {QStringLiteral("name"), QStringLiteral("NovaEmu Core (legacy)")}}},
        {QStringLiteral("foxhound"), pin(QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex()))},
        {QStringLiteral("fake-no-precache"), pin(QString(64, QLatin1Char('0')))},
        {QStringLiteral("fake-port"), pin({})},
        {QStringLiteral("fake-release"), QJsonObject{{QStringLiteral("tag"), QStringLiteral("v-fixture")},
                                                {QStringLiteral("asset"), QStringLiteral("fixture.zip")},
                                                {QStringLiteral("sha256"), QString(64, QLatin1Char('0'))},
                                                {QStringLiteral("url"), QUrl::fromLocalFile(asset.fileName()).toString()},
                                                {QStringLiteral("executable"), QStringLiteral("fixture.exe")}}},
        {QStringLiteral("fake-source"), QJsonObject{{QStringLiteral("commit"), QString(40, QLatin1Char('0'))},
                                                    {QStringLiteral("repo"), QStringLiteral("file:///nowhere")}}}
    }).toJson());
    feed.close();
    qputenv("XSEMU_RUNNER_FEED", feed.fileName().toUtf8());
}

void TestQuickStart::installOnlyAfterConfirmationAndSaveOnlyToChosenGame()
{
    using State = RunnerManager::State;
    const QString nvidia = QStringLiteral("foxhound");
    const QString percy = QStringLiteral("fake-no-precache");
    const QString other = QStringLiteral("fake-port-b");
    const QString global = QStringLiteral("fake-release");
    Services s;
    s.settings.setArtLookups(false);
    s.settings.setDefaultRunner(global);
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    QVERIFY(s.library.games().size() >= 2);
    FirstLaunchPage page(s);
    page.resize(960, 720);
    page.setStep(FirstLaunchPage::RunnerStep);
    page.show();
    QSignalSpy launches(&s.emulator, &EmulatorController::stateChanged);
    QVERIFY(runner(page, QStringLiteral("xsemu"))->isChecked());
    runner(page, nvidia)->click(); // no runner is recommended over the default for a GPU vendor now
    QVERIFY(runner(page, nvidia)->isChecked());
    const auto badges = runner(page, nvidia)->parentWidget()->findChildren<Badge*>();
    for (const QString& text : {QStringLiteral("NVIDIA · AMD"),
                               QStringLiteral("Precaching supported · victory.exe warm"), QStringLiteral("Not installed")}) {
        QVERIFY2(std::any_of(badges.begin(), badges.end(), [&](Badge* badge) { return badge->isVisible() && badge->text() == text; }),
                 qPrintable(text));
    }
    QCOMPARE(page.findChildren<QRadioButton*>().size(), Runners::curated().size());
    QVERIFY(!runner(page, QStringLiteral("fake-port"))->isEnabled());
    auto* select = page.findChild<QComboBox*>(QStringLiteral("quickStartGame"));
    QVERIFY(select);
    const QString untouched = select->currentData().toString();
    select->setCurrentIndex(1);
    const QString chosen = select->currentData().toString();
    QVERIFY(chosen != untouched);
    s.settings.setGameOverride(untouched, QStringLiteral("runner"), other);
    QCOMPARE(s.runners.status(nvidia).state, State::NotInstalled);

    runner(page, QStringLiteral("fake-source"))->click();
    QVERIFY(action(page, QStringLiteral("Build runner…")));
    runner(page, percy)->click();
    QVERIFY(click(page, QStringLiteral("Install runner…")));
    QVERIFY(click(page, QStringLiteral("Cancel")));
    QCOMPARE(s.runners.status(percy).state, State::NotInstalled);
    QVERIFY(click(page, QStringLiteral("Install runner…")));
    QVERIFY(click(page, QStringLiteral("Download and install")));
    QTRY_COMPARE(s.runners.status(percy).state, State::Failed);
    QVERIFY(action(page, QStringLiteral("Try install again…")));
    QVERIFY(!s.settings.firstLaunchDone());
    QCOMPARE(s.settings.runnerFor(chosen), global);

    runner(page, nvidia)->click();
    QVERIFY(click(page, QStringLiteral("Install runner…")));
    QVERIFY(click(page, QStringLiteral("Download and install")));
    QVERIFY(click(page, QStringLiteral("Cancel install")));
    QCOMPARE(s.runners.status(nvidia).state, State::NotInstalled);
    QCOMPARE(s.settings.runnerFor(chosen), global);
    QVERIFY(click(page, QStringLiteral("Install runner…")));
    QVERIFY(click(page, QStringLiteral("Download and install")));
    QTRY_VERIFY(s.settings.firstLaunchDone());
    QVERIFY(s.runners.isRunnable(nvidia));
    QCOMPARE(s.settings.runnerFor(chosen), nvidia);
    QCOMPARE(s.settings.runnerFor(untouched), other);
    QCOMPARE(s.settings.defaultRunner(), global);
    QCOMPARE(launches.count(), 0);
}

void TestQuickStart::aFailureInsideTheStartDoesNotStrandTheRunnerStep()
{
    const QString id = QStringLiteral("fake-release");
    // a folder where the download's .part file goes makes the first step fail inside install(), before
    // it returns: the wizard must already know the install exists, or it stays "Installing" for good
    const QString part = QDir(Paths::runnerDir(id)).filePath(QStringLiteral("download/fixture.zip.part"));
    QVERIFY(QDir().mkpath(part));

    Services s;
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.settings.setFirstLaunchDone(false);
    s.library.rescanNow();
    FirstLaunchPage page(s);
    page.resize(960, 720);
    page.setStep(FirstLaunchPage::RunnerStep);
    page.show();
    QTRY_VERIFY(!s.library.games().isEmpty());
    runner(page, id)->click();
    QVERIFY(click(page, QStringLiteral("Install runner…")));
    QVERIFY(click(page, QStringLiteral("Download and install")));
    QCOMPARE(s.runners.status(id).state, RunnerManager::State::Failed);
    QVERIFY2(action(page, QStringLiteral("Try install again…")), "the wizard is still pending after the failure");
    QVERIFY(action(page, QStringLiteral("Skip for now")));
    QVERIFY(!s.settings.firstLaunchDone());
}

void TestQuickStart::canFinishWithoutAGame()
{
    Services s;
    s.settings.setDefaultRunner(QStringLiteral("fake-release"));
    s.settings.setGameFolders({});
    s.settings.setFirstLaunchDone(false);
    s.library.rescanNow();
    FirstLaunchPage page(s);
    page.setStep(FirstLaunchPage::FoldersStep);
    page.show();
    QVERIFY(click(page, QStringLiteral("Continue")));
    QVERIFY(!runner(page, QStringLiteral("xsemu"))->isEnabled());
    QVERIFY(click(page, QStringLiteral("Open library")));
    QVERIFY(s.settings.firstLaunchDone());
    QCOMPARE(s.settings.defaultRunner(), QStringLiteral("fake-release"));
}

void TestQuickStart::keepsSetupRowsWhenCustomRunnerIsAddedAfterSetup()
{
    Services s;
    s.settings.setGameFolders({});
    s.settings.setFirstLaunchDone(false);
    s.library.rescanNow();
    FirstLaunchPage page(s);
    page.setStep(FirstLaunchPage::RunnerStep);
    page.show();
    QVERIFY(click(page, QStringLiteral("Open library")));
    QVERIFY(s.settings.firstLaunchDone());
    page.hide();

    const qsizetype initialSpecs = s.runners.specs().size();
    const auto initialRows = page.findChildren<QRadioButton*>();
    const QString repo = QStringLiteral("fixture/victory");
    const QJsonObject source{{QStringLiteral("commit"), QString(40, QLatin1Char('a'))},
                             {QStringLiteral("tree"), QString(40, QLatin1Char('b'))},
                             {QStringLiteral("needsTables"), false}};
    const auto custom = CustomRunner::victory(repo, source);
    QVERIFY(custom);
    s.settings.setCustomRunner(repo, source.toVariantMap());
    s.runners.setSettings(&s.settings);
    QCOMPARE(s.runners.specs().size(), initialSpecs + 1);
    const auto updatedRows = page.findChildren<QRadioButton*>();
    QCOMPARE(updatedRows.size(), initialRows.size() + 1);
    QVERIFY(std::all_of(initialRows.begin(), initialRows.end(), [&](QRadioButton* pick) { return updatedRows.contains(pick); }));
    auto* pick = runner(page, custom->id);
    QVERIFY(pick);
    QCOMPARE(pick->text(), custom->name);
    QVERIFY(s.settings.firstLaunchDone());
}

QTEST_MAIN(TestQuickStart)
#include "tst_quickstart.moc"
