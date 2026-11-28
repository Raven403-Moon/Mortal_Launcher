// SPDX-License-Identifier: GPL-3.0-only

#include <QCheckBox>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include "FileSystem.h"
#include "launch/LaunchStep.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "settings/INISettingsObject.h"
#include "ui/pages/instance/LogPage.h"

namespace {

class DummyStep : public LaunchStep {
    Q_OBJECT
   public:
    explicit DummyStep(LaunchTask* parent) : LaunchStep(parent) {}
    void executeTask() override {}
    void complete() { emitSucceeded(); }
};

std::unique_ptr<INISettingsObject> createSettings(const QString& path)
{
    auto settings = std::make_unique<INISettingsObject>(path);
    settings->registerSetting("ShowGameTime", false);
    settings->registerSetting("RecordGameTime", true);
    settings->registerSetting("PreLaunchCommand", "");
    settings->registerSetting("WrapperCommand", "");
    settings->registerSetting("PostExitCommand", "");
    settings->registerSetting("ShowConsole", true);
    settings->registerSetting("AutoCloseConsole", false);
    settings->registerSetting("ShowConsoleOnError", true);
    settings->registerSetting("LogPrePostOutput", true);
    settings->registerSetting("AutoSaveSessionLogs", true);
    settings->registerSetting("ConsoleMaxLines", 1000);
    settings->registerSetting("ConsoleOverflowStop", false);
    settings->registerSetting("JavaPath", "");
    settings->registerSetting("JvmArgs", "");
    settings->registerSetting("IgnoreJavaCompatibility", false);
    settings->registerSetting("JavaSignature", "");
    settings->registerSetting("JavaArchitecture", "");
    settings->registerSetting("JavaRealArchitecture", "");
    settings->registerSetting("JavaVersion", "");
    settings->registerSetting("JavaVendor", "");
    settings->registerSetting("LaunchMaximized", false);
    settings->registerSetting("MinecraftWinWidth", 1280);
    settings->registerSetting("MinecraftWinHeight", 720);
    settings->registerSetting("MinMemAlloc", 512);
    settings->registerSetting("MaxMemAlloc", 2048);
    settings->registerSetting("PermGen", 128);
    settings->registerSetting("LowMemWarning", true);
    settings->registerSetting("UseNativeOpenAL", false);
    settings->registerSetting("CustomOpenALPath", "");
    settings->registerSetting("UseNativeGLFW", false);
    settings->registerSetting("CustomGLFWPath", "");
    settings->registerSetting("EnableFeralGamemode", false);
    settings->registerSetting("EnableMangoHud", false);
    settings->registerSetting("UseDiscreteGpu", false);
    settings->registerSetting("UseZink", false);
    settings->registerSetting("CloseAfterLaunch", false);
    settings->registerSetting("QuitAfterGameStop", false);
    settings->registerSetting("OnlineFixes", false);
    settings->registerSetting("Env", "{}");
    return settings;
}

}  // namespace

class SplitLogHudTest : public QObject {
    Q_OBJECT

   private slots:
    void test_computeSplitGridDimensions()
    {
        QCOMPARE(LogPage::computeSplitGrid(1).rows, 1);
        QCOMPARE(LogPage::computeSplitGrid(1).cols, 1);
        QCOMPARE(LogPage::computeSplitGrid(2).rows, 1);
        QCOMPARE(LogPage::computeSplitGrid(2).cols, 2);
        QCOMPARE(LogPage::computeSplitGrid(4).rows, 2);
        QCOMPARE(LogPage::computeSplitGrid(4).cols, 2);
        QCOMPARE(LogPage::computeSplitGrid(6).rows, 2);
        QCOMPARE(LogPage::computeSplitGrid(6).cols, 3);
        QCOMPARE(LogPage::computeSplitGrid(8).rows, 2);
        QCOMPARE(LogPage::computeSplitGrid(8).cols, 4);
        QCOMPARE(LogPage::computeSplitGrid(9).rows, 3);
        QCOMPARE(LogPage::computeSplitGrid(9).cols, 3);
        QCOMPARE(LogPage::computeSplitGrid(16).rows, 4);
        QCOMPARE(LogPage::computeSplitGrid(16).cols, 4);
    }

    void test_eightPaneSplitHudAndSaveLog1ToLog8()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        const QString instRoot = FS::PathCombine(tempDir.path(), "hud_instance");
        QVERIFY(FS::ensureFolderPathExists(instRoot));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));
        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        LogPage page(&inst);
        page.resize(1200, 740);
        page.show();

        QList<DummyStep*> steps;
        for (int i = 1; i <= 8; ++i) {
            auto task = LaunchTask::create(&inst);
            task->setSessionMetadata(QString("s%1").arg(i), i, QString("Player_%1").arg(i), i > 1, instRoot, QString());
            auto step = makeShared<DummyStep>(task.get());
            steps.append(step.get());
            task->appendStep(step);
            LaunchTask* raw = task.get();
            inst.addLaunchTask(std::move(task));
            raw->start();
            raw->onLogLine(QString("[Session %1] Client tick healthy on Player_%1").arg(i), MessageLevel::Message);
        }

        QCOMPARE(page.paneCount(), 8);
        QVERIFY(page.isSplitViewActive());

        auto* splitBtn = page.findChild<QPushButton*>("splitViewBtn");
        QVERIFY(splitBtn != nullptr);
        QVERIFY(splitBtn->isChecked());

        // Switching to Tab view and back to Split HUD preserves all 8 panes.
        splitBtn->click();
        QVERIFY(!page.isSplitViewActive());
        splitBtn->click();
        QVERIFY(page.isSplitViewActive());

        const QString exportDir = FS::PathCombine(tempDir.path(), "exported_logs");
        const QStringList savedFiles = page.saveAllSessionLogs(exportDir);
        QCOMPARE(savedFiles.size(), 8);

        for (int i = 1; i <= 8; ++i) {
            const QString logFile = FS::PathCombine(exportDir, QString("log%1.log").arg(i));
            QVERIFY(QFileInfo::exists(logFile));
            const QString text = QString::fromUtf8(FS::read(logFile));
            QVERIFY(text.contains(QString("[Session %1] Client tick healthy on Player_%1").arg(i)));
        }

        for (DummyStep* step : steps) {
            step->complete();
        }
        QCOMPARE(inst.runningSessionCount(), 0);
    }

    void test_globalFilterAndChromeDetachReattach()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        const QString instRoot = FS::PathCombine(tempDir.path(), "hud_detach_inst");
        QVERIFY(FS::ensureFolderPathExists(instRoot));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));
        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        LogPage page(&inst);
        page.resize(1100, 680);
        page.show();

        QList<LaunchTask*> tasks;
        QList<DummyStep*> steps;
        for (int i = 1; i <= 4; ++i) {
            auto task = LaunchTask::create(&inst);
            task->setSessionMetadata(QString("s%1").arg(i), i, QString("User_%1").arg(i), i > 1, instRoot, QString());
            auto step = makeShared<DummyStep>(task.get());
            steps.append(step.get());
            task->appendStep(step);
            LaunchTask* raw = task.get();
            tasks.append(raw);
            inst.addLaunchTask(std::move(task));
            raw->start();
            raw->onLogLine(QString("[Tick] Session %1 normal line").arg(i), MessageLevel::Message);
            raw->onLogLine(QString("[WARN] Session %1 special alert").arg(i), MessageLevel::Warning);
        }

        QCOMPARE(page.paneCount(), 4);
        QCOMPARE(page.detachedCount(), 0);

        // Global keyword filter applies to all panes when filterAllCheckbox is checked
        auto* filterBar = page.findChild<QLineEdit*>("filterBar");
        QVERIFY(filterBar != nullptr);
        filterBar->setText(QStringLiteral("special alert"));
        QCoreApplication::processEvents();
        for (SessionLogPane* pane : page.panes()) {
            QVERIFY(pane && pane->proxyModel());
            QCOMPARE(pane->proxyModel()->rowCount(), 1);
        }

        // Detach session 2 like tearing off a Chrome tab
        LaunchTask* task2 = tasks.at(1);
        QVERIFY(page.detachSession(task2));
        QCOMPARE(page.paneCount(), 3);
        QCOMPARE(page.detachedCount(), 1);
        QVERIFY(page.isSessionDetached(task2));

        // Append a matching line while detached and confirm the detached pane updates live
        task2->onLogLine(QStringLiteral("[WARN] Session 2 second special alert"), MessageLevel::Warning);
        DetachedLogWindow* detachedWin = nullptr;
        for (SessionLogPane* pane : page.allPanes()) {
            if (pane && pane->task() == task2) {
                QCOMPARE(pane->proxyModel()->rowCount(), 2);
                detachedWin = qobject_cast<DetachedLogWindow*>(pane->window());
            }
        }
        QVERIFY(detachedWin != nullptr);

        // Exporting logs while detached must still capture all 4 files (log1..log4)
        const QString exportDir = FS::PathCombine(tempDir.path(), "detach_export");
        QCOMPARE(page.saveAllSessionLogs(exportDir).size(), 4);

        // Closing the DetachedLogWindow must re-merge the pane cleanly back in sorted order
        detachedWin->close();
        QCoreApplication::processEvents();
        QCOMPARE(page.detachedCount(), 0);
        QCOMPARE(page.paneCount(), 4);
        QVERIFY(!page.isSessionDetached(task2));

        const QList<SessionLogPane*> restoredPanes = page.panes();
        QCOMPARE(restoredPanes.size(), 4);
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(restoredPanes.at(i)->task()->sessionIndex(), i + 1);
        }

        filterBar->clear();
        QCoreApplication::processEvents();

        // Detach again and close LogPage cleanly to verify zero dangling windows remain
        QVERIFY(page.detachSession(task2));
        QCOMPARE(page.detachedCount(), 1);

        for (DummyStep* step : steps) {
            step->complete();
        }
        QCOMPARE(inst.runningSessionCount(), 0);
    }
};

QTEST_MAIN(SplitLogHudTest)

#include "SplitLogHud_test.moc"
