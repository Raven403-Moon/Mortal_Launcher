// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "FileSystem.h"
#include "launch/LaunchPrepGate.h"
#include "launch/LaunchStep.h"
#include "launch/LaunchTask.h"
#include "launch/MultiLaunchOptions.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/launch/AutoInstallJava.h"
#include "minecraft/launch/PrepareSessionOverlay.h"
#include "settings/INISettingsObject.h"
#include "ui/WindowTiler.h"
#include "java/JavaUtils.h"

namespace {

class PauseLaunchStep : public LaunchStep {
    Q_OBJECT
   public:
    explicit PauseLaunchStep(LaunchTask* parent) : LaunchStep(parent) {}

    void executeTask() override {}
    void complete() { emitSucceeded(); }
};

std::unique_ptr<INISettingsObject> createTestGlobalSettings(const QString& iniPath)
{
    auto globalSettings = std::make_unique<INISettingsObject>(iniPath);

    globalSettings->registerSetting("ShowGameTime", false);
    globalSettings->registerSetting("RecordGameTime", true);
    globalSettings->registerSetting("PreLaunchCommand", "");
    globalSettings->registerSetting("WrapperCommand", "");
    globalSettings->registerSetting("PostExitCommand", "");
    globalSettings->registerSetting("ShowConsole", false);
    globalSettings->registerSetting("AutoCloseConsole", false);
    globalSettings->registerSetting("ShowConsoleOnError", true);
    globalSettings->registerSetting("LogPrePostOutput", true);
    globalSettings->registerSetting("ConsoleMaxLines", 1000);
    globalSettings->registerSetting("ConsoleOverflowStop", false);

    globalSettings->registerSetting("JavaPath", "");
    globalSettings->registerSetting("JvmArgs", "");
    globalSettings->registerSetting("IgnoreJavaCompatibility", false);
    globalSettings->registerSetting("JavaSignature", "");
    globalSettings->registerSetting("JavaArchitecture", "");
    globalSettings->registerSetting("JavaRealArchitecture", "");
    globalSettings->registerSetting("JavaVersion", "");
    globalSettings->registerSetting("JavaVendor", "");
    globalSettings->registerSetting("LaunchMaximized", false);
    globalSettings->registerSetting("MinecraftWinWidth", 854);
    globalSettings->registerSetting("MinecraftWinHeight", 480);
    globalSettings->registerSetting("MinMemAlloc", 512);
    globalSettings->registerSetting("MaxMemAlloc", 4096);
    globalSettings->registerSetting("PermGen", 128);
    globalSettings->registerSetting("LowMemWarning", true);
    globalSettings->registerSetting("UseNativeOpenAL", false);
    globalSettings->registerSetting("CustomOpenALPath", "");
    globalSettings->registerSetting("UseNativeGLFW", false);
    globalSettings->registerSetting("CustomGLFWPath", "");
    globalSettings->registerSetting("EnableFeralGamemode", false);
    globalSettings->registerSetting("EnableMangoHud", false);
    globalSettings->registerSetting("UseDiscreteGpu", false);
    globalSettings->registerSetting("UseZink", false);
    globalSettings->registerSetting("CloseAfterLaunch", false);
    globalSettings->registerSetting("QuitAfterGameStop", false);
    globalSettings->registerSetting("OnlineFixes", false);
    globalSettings->registerSetting("Env", "{}");

    return globalSettings;
}

}  // namespace

class MultiSessionTest : public QObject {
    Q_OBJECT

   private slots:
    void test_baseInstanceSessionTracking()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createTestGlobalSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        const QString instRoot = FS::PathCombine(tempDir.path(), "instance1");
        QVERIFY(FS::ensureFolderPathExists(instRoot));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));

        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        QSignalSpy runningSpy(&inst, &BaseInstance::runningStatusChanged);
        QSignalSpy countSpy(&inst, &BaseInstance::runningSessionCountChanged);

        QVERIFY(inst.canLaunch());
        QVERIFY(!inst.isRunning());
        QCOMPARE(inst.runningSessionCount(), 0);
        QVERIFY(!inst.hasPrimarySessionActive());

        auto task1 = LaunchTask::create(&inst);
        const int idx1 = inst.allocateSessionIndex();
        QCOMPARE(idx1, 1);
        task1->setSessionMetadata("s1", idx1, "PlayerOne", false, inst.gameRoot(), inst.getNativePath());
        LaunchTask* task1Ptr = task1.get();
        inst.addLaunchTask(std::move(task1));

        QVERIFY(inst.isRunning());
        QVERIFY(inst.canLaunch());
        QCOMPARE(inst.runningSessionCount(), 1);
        QVERIFY(inst.hasPrimarySessionActive());
        QCOMPARE(task1Ptr->sessionLabel(), QString("#1 - PlayerOne"));

        auto task2 = LaunchTask::create(&inst);
        const int idx2 = inst.allocateSessionIndex();
        QCOMPARE(idx2, 2);
        const QString overlayRoot = FS::PathCombine(instRoot, ".sessions", "s2");
        const QString overlayNatives = FS::PathCombine(instRoot, ".sessions", "s2_natives");
        task2->setSessionMetadata("s2", idx2, "PlayerTwo", true, overlayRoot, overlayNatives);
        LaunchTask* task2Ptr = task2.get();
        inst.addLaunchTask(std::move(task2));

        QVERIFY(inst.isRunning());
        QCOMPARE(inst.runningSessionCount(), 2);
        QVERIFY(inst.hasPrimarySessionActive());
        QCOMPARE(task2Ptr->effectiveGameRoot(), overlayRoot);
        QCOMPARE(task2Ptr->effectiveNativePath(), overlayNatives);

        // Ending primary session leaves overlay running and opens primary slot again.
        QVERIFY(task1Ptr->abort());
        QVERIFY(inst.isRunning());
        QCOMPARE(inst.runningSessionCount(), 1);
        QVERIFY(!inst.hasPrimarySessionActive());

        auto task3 = LaunchTask::create(&inst);
        const bool useOverlay3 = inst.hasPrimarySessionActive();
        QVERIFY(!useOverlay3);
        const int idx3 = inst.allocateSessionIndex();
        QCOMPARE(idx3, 3);
        task3->setSessionMetadata("s3", idx3, "PlayerThree", useOverlay3, inst.gameRoot(), inst.getNativePath());
        LaunchTask* task3Ptr = task3.get();
        inst.addLaunchTask(std::move(task3));

        QCOMPARE(inst.runningSessionCount(), 2);
        QVERIFY(inst.hasPrimarySessionActive());

        QVERIFY(task2Ptr->abort());
        QCOMPARE(inst.runningSessionCount(), 1);
        QVERIFY(inst.isRunning());

        QVERIFY(task3Ptr->abort());
        QCOMPARE(inst.runningSessionCount(), 0);
        QVERIFY(!inst.isRunning());
        QVERIFY(!inst.hasPrimarySessionActive());

        // Unique session indices are preserved while finished session panes remain open.
        QCOMPARE(inst.allocateSessionIndex(), 4);

        // Sequence counter resets cleanly once finished panes are cleared.
        inst.clearFinishedLaunchTasks();
        QCOMPARE(inst.allocateSessionIndex(), 1);

        QVERIFY(runningSpy.count() >= 2);
        QVERIFY(countSpy.count() >= 5);
    }

    void test_playtimeRefCounting()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createTestGlobalSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        const QString instRoot = FS::PathCombine(tempDir.path(), "instance_time");
        QVERIFY(FS::ensureFolderPathExists(instRoot));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));

        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);
        QCOMPARE(inst.settings()->get("totalTimePlayed").toLongLong(), 0);

        inst.setMinecraftRunning(true);
        inst.setMinecraftRunning(true);
        QTest::qWait(1100);

        // Stopping first session must not commit elapsed time while second session runs.
        inst.setMinecraftRunning(false);
        QCOMPARE(inst.settings()->get("totalTimePlayed").toLongLong(), 0);

        // Stopping final session commits elapsed playtime.
        inst.setMinecraftRunning(false);
        QVERIFY(inst.settings()->get("totalTimePlayed").toLongLong() >= 1);
        QVERIFY(inst.settings()->get("lastTimePlayed").toLongLong() >= 1);
    }

    void test_prepareSessionOverlayIsolationAndCleanup()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createTestGlobalSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        const QString instRoot = FS::PathCombine(tempDir.path(), "instance_overlay");
        const QString masterGame = FS::PathCombine(instRoot, ".minecraft");
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(masterGame, "mods")));
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(masterGame, "resourcepacks")));
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(masterGame, "shaderpacks")));
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(masterGame, "saves", "world1")));
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(masterGame, "config")));

        const QString masterMod = FS::PathCombine(masterGame, "mods", "shared-mod.jar");
        const QString masterSave = FS::PathCombine(masterGame, "saves", "world1", "level.dat");
        const QString masterOptions = FS::PathCombine(masterGame, "options.txt");
        const QString masterConfig = FS::PathCombine(masterGame, "config", "mod.toml");
        const QString masterLock = FS::PathCombine(masterGame, "config", "runtime.lock");

        FS::write(masterMod, QByteArray("shared-mod-bytes"));
        FS::write(masterSave, QByteArray("world-bytes"));
        FS::write(masterOptions, QByteArray("fov:70\n"));
        FS::write(FS::PathCombine(masterGame, "servers.dat"), QByteArray("servers-bytes"));
        FS::write(masterConfig, QByteArray("enabled=true\n"));
        FS::write(masterLock, QByteArray("locked"));

        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));
        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        const QString sessionGame = FS::PathCombine(instRoot, ".sessions", "s2_test");
        const QString sessionNatives = FS::PathCombine(instRoot, ".sessions", "s2_test_natives");

        auto task = LaunchTask::create(&inst);
        task->setSessionMetadata("s2_test", 2, "AltAccount", true, sessionGame, sessionNatives);
        LaunchTask* taskPtr = task.get();

        auto prepareStep = makeShared<PrepareSessionOverlay>(taskPtr, masterGame, sessionGame, sessionNatives);
        auto pauseStep = makeShared<PauseLaunchStep>(taskPtr);
        task->appendStep(prepareStep);
        task->appendStep(pauseStep);

        inst.addLaunchTask(std::move(task));
        taskPtr->start();

        QVERIFY(taskPtr->isSessionActive());
        QVERIFY(QFileInfo::exists(sessionGame));
        QVERIFY(QFileInfo::exists(sessionNatives));

        // Shared asset directories must be NTFS junctions pointing to master without duplicating files.
        QVERIFY(FS::isJunction(FS::PathCombine(sessionGame, "mods")));
        QVERIFY(FS::isJunction(FS::PathCombine(sessionGame, "resourcepacks")));
        QVERIFY(FS::isJunction(FS::PathCombine(sessionGame, "shaderpacks")));
        QVERIFY(FS::isJunction(FS::PathCombine(sessionGame, "saves")));
        QCOMPARE(FS::read(FS::PathCombine(sessionGame, "mods", "shared-mod.jar")), QByteArray("shared-mod-bytes"));

        // Per-session configuration files must be isolated copies, excluding .lock files.
        const QString sessionOptions = FS::PathCombine(sessionGame, "options.txt");
        QVERIFY(QFileInfo::exists(sessionOptions));
        QVERIFY(!FS::isJunction(sessionOptions));
        QVERIFY(QFileInfo::exists(FS::PathCombine(sessionGame, "servers.dat")));
        QVERIFY(QFileInfo::exists(FS::PathCombine(sessionGame, "config", "mod.toml")));
        QVERIFY(!QFileInfo::exists(FS::PathCombine(sessionGame, "config", "runtime.lock")));

        FS::write(sessionOptions, QByteArray("fov:95\n"));
        QCOMPARE(FS::read(masterOptions), QByteArray("fov:70\n"));

        // Completing the session triggers PrepareSessionOverlay::finalize() and removes temporary directories.
        pauseStep->complete();

        QVERIFY(!taskPtr->isSessionActive());
        QVERIFY(!inst.isRunning());
        QCOMPARE(inst.runningSessionCount(), 0);
        QVERIFY(!QFileInfo::exists(sessionGame));
        QVERIFY(!QFileInfo::exists(sessionNatives));

        // Master files must remain intact after overlay cleanup.
        QCOMPARE(FS::read(masterMod), QByteArray("shared-mod-bytes"));
        QCOMPARE(FS::read(masterSave), QByteArray("world-bytes"));
        QCOMPARE(FS::read(masterOptions), QByteArray("fov:70\n"));
        QCOMPARE(FS::read(masterConfig), QByteArray("enabled=true\n"));
    }

    void test_launchPrepGateSerialization()
    {
        LaunchPrepGate gate;
        int activePrepCount = 0;
        int maxConcurrentPrep = 0;
        QList<int> order;

        QList<QObject*> tokens;
        for (int i = 1; i <= 8; ++i) {
            auto* token = new QObject(this);
            tokens.append(token);
            gate.acquire(token, [i, token, &gate, &activePrepCount, &maxConcurrentPrep, &order]() {
                activePrepCount++;
                maxConcurrentPrep = qMax(maxConcurrentPrep, activePrepCount);
                order.append(i);
                QTimer::singleShot(10, token, [&gate, &activePrepCount, token]() {
                    activePrepCount--;
                    gate.release(token);
                });
            });
        }

        QTRY_COMPARE_WITH_TIMEOUT(order.size(), 8, 5000);
        QCOMPARE(maxConcurrentPrep, 1);
        QCOMPARE(order, (QList<int>{ 1, 2, 3, 4, 5, 6, 7, 8 }));
        QTRY_VERIFY_WITH_TIMEOUT(gate.activeToken() == nullptr, 2000);
        QCOMPARE(gate.waitingCount(), 0);
    }

    void test_javaRuntimeCompletenessCheck()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        const QString emptyDir = FS::PathCombine(tempDir.path(), "empty_jre");
        QVERIFY(!AutoInstallJava::isJavaRuntimeComplete(emptyDir));
        QVERIFY(FS::ensureFolderPathExists(emptyDir));
        QVERIFY(!AutoInstallJava::isJavaRuntimeComplete(emptyDir));

        // Reproduces 27% ManifestDownloadTask partial state: bin/javaw.exe exists before lib/jvm.cfg.
        const QString partialDir = FS::PathCombine(tempDir.path(), "partial_jre");
        const QString partialExe = FS::PathCombine(partialDir, "bin", JavaUtils::javaExecutable);
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(partialDir, "bin")));
        FS::write(partialExe, QByteArray("stub-exe"));
        QVERIFY(!AutoInstallJava::isJavaRuntimeComplete(partialDir));

        // Empty lib folder without jvm.cfg must still fail completeness check.
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(partialDir, "lib")));
        QVERIFY(!AutoInstallJava::isJavaRuntimeComplete(partialDir));

        // Adding non-empty lib/jvm.cfg satisfies completeness.
        const QString jvmCfg = FS::PathCombine(partialDir, "lib", "jvm.cfg");
        FS::write(jvmCfg, QByteArray("-server KNOWN\n"));
        QVERIFY(AutoInstallJava::isJavaRuntimeComplete(partialDir));

        // Active downloading marker forces incomplete even if files are present.
        const QString downloadingMarker = FS::PathCombine(partialDir, ".mortal_downloading");
        FS::write(downloadingMarker, QByteArray("in-progress"));
        QVERIFY(!AutoInstallJava::isJavaRuntimeComplete(partialDir));
        QFile::remove(downloadingMarker);
        QVERIFY(AutoInstallJava::isJavaRuntimeComplete(partialDir));
    }

    void test_sessionLogNumberedFileSaving()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createTestGlobalSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        globalSettings->registerSetting("AutoSaveSessionLogs", true);

        const QString instRoot = FS::PathCombine(tempDir.path(), "inst_logs");
        QVERIFY(FS::ensureFolderPathExists(instRoot));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));
        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        for (int s = 1; s <= 4; ++s) {
            auto task = LaunchTask::create(&inst);
            task->setSessionMetadata(QString("s%1").arg(s), s, QString("Player_%1").arg(s), s > 1, instRoot, QString());
            auto step = makeShared<PauseLaunchStep>(task.get());
            task->appendStep(step);
            LaunchTask* raw = task.get();
            inst.addLaunchTask(std::move(task));
            raw->start();
            raw->onLogLine(QString("Session %1 booted").arg(s), MessageLevel::Launcher);
            step->complete();

            const QString expectedPath = FS::PathCombine(instRoot, "logs", QString("log%1.log").arg(s));
            QCOMPARE(raw->defaultSessionLogPath(), expectedPath);
            QVERIFY(QFileInfo::exists(expectedPath));
            const QString content = QString::fromUtf8(FS::read(expectedPath));
            QVERIFY(content.contains(QString("Session %1 booted").arg(s)));
        }
    }

    void test_saveIsolationOverlayAndMemoryOverride()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = createTestGlobalSettings(FS::PathCombine(tempDir.path(), "global.cfg"));
        const QString instRoot = FS::PathCombine(tempDir.path(), "inst_iso");
        const QString gameRoot = FS::PathCombine(instRoot, "minecraft");
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(gameRoot, "mods")));
        QVERIFY(FS::ensureFolderPathExists(FS::PathCombine(gameRoot, "saves", "WorldOne")));
        FS::write(FS::PathCombine(gameRoot, "mods", "example.jar"), QByteArray("moddata"));
        FS::write(FS::PathCombine(gameRoot, "saves", "WorldOne", "level.dat"), QByteArray("leveldata"));

        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));
        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        // Verify javaArguments respects overrideMaxMemMiB
        const QStringList defaultArgs = inst.javaArguments(0);
        QVERIFY(defaultArgs.contains(QStringLiteral("-Xmx4096m")));
        const QStringList cappedArgs = inst.javaArguments(1536);
        QVERIFY(cappedArgs.contains(QStringLiteral("-Xmx1536m")));

        // Verify overlay with isolateSaves=true keeps mods shared but creates empty isolated saves/
        auto task = LaunchTask::create(&inst);
        const QString sessionDir = FS::PathCombine(instRoot, ".sessions", "s2_iso");
        const QString nativeDir = FS::PathCombine(instRoot, ".sessions", "s2_iso_natives");
        task->setIsolateSaves(true);

        auto overlay = makeShared<PrepareSessionOverlay>(task.get(), gameRoot, sessionDir, nativeDir);
        auto pauseStep = makeShared<PauseLaunchStep>(task.get());
        QSignalSpy overlaySpy(overlay.get(), &Task::succeeded);
        task->appendStep(overlay);
        task->appendStep(pauseStep);
        task->start();
        QTRY_COMPARE_WITH_TIMEOUT(overlaySpy.count(), 1, 5000);

        QVERIFY(QFileInfo::exists(FS::PathCombine(sessionDir, "mods", "example.jar")));
        QVERIFY(QFileInfo(FS::PathCombine(sessionDir, "saves")).isDir());
        QVERIFY(!QFileInfo::exists(FS::PathCombine(sessionDir, "saves", "WorldOne", "level.dat")));

        pauseStep->complete();
        QTRY_VERIFY_WITH_TIMEOUT(task->isFinished(), 5000);
        QVERIFY(task->wasSuccessful());
        QVERIFY(!QFileInfo::exists(sessionDir));

        FS::removeSessionOverlay(FS::PathCombine(instRoot, ".sessions"));
    }

    void test_ramBudgetPresetsAndServerValidation()
    {
        // RAM recommendations and budget warning
        QCOMPARE(MultiLaunchOptions::recommendedSafeSessionRamMiB(16384, 12000, 4, 4096), 2496);
        QCOMPARE(MultiLaunchOptions::recommendedSafeSessionRamMiB(8192, 4000, 8, 4096), 512);
        QVERIFY(MultiLaunchOptions::computeRamBudgetWarning(8000, 16384, 4, 3072));
        QVERIFY(!MultiLaunchOptions::computeRamBudgetWarning(16000, 32768, 4, 2048));

        // Server target validation
        QString err;
        auto validTarget = MultiLaunchOptions::parseServerTarget(QStringLiteral("mc.example.com:25566"), &err);
        QVERIFY(validTarget != nullptr);
        QCOMPARE(validTarget->address, QStringLiteral("mc.example.com"));
        QCOMPARE(validTarget->port, quint16(25566));

        auto rejected = MultiLaunchOptions::parseServerTarget(QStringLiteral("mc.example.com;whoami"), &err);
        QVERIFY(rejected == nullptr);
        QVERIFY(!err.isEmpty());
        QVERIFY(MultiLaunchOptions::parseServerTarget(QStringLiteral("-Dfml=inject"), &err) == nullptr);
        QVERIFY(MultiLaunchOptions::parseServerTarget(QStringLiteral("\\\\unc\\host"), &err) == nullptr);

        // Presets JSON persistence
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        MultiLaunchOptions opts;
        opts.copiesPerAccount = 6;
        opts.mode = LaunchMode::Offline;
        opts.serverAddress = QStringLiteral("play.test.local:25565");
        opts.offlineName = QStringLiteral("Squad");
        opts.windowSizeOverride = QSize(640, 360);
        opts.maxMemOverrideMiB = 1536;
        opts.isolateSaves = true;
        opts.autoTileWindows = true;
        opts.autoRestartOnCrash = true;

        const MultiLaunchPreset saved = MultiLaunchPreset::fromOptions(QStringLiteral("Raid\nSix"), opts);
        QCOMPARE(saved.name, QStringLiteral("RaidSix"));
        QVERIFY(MultiLaunchPreset::savePresets(tempDir.path(), { saved }));

        const auto loaded = MultiLaunchPreset::loadPresets(tempDir.path());
        QCOMPARE(loaded.size(), 1);
        const MultiLaunchPreset& p = loaded.first();
        QCOMPARE(p.name, QStringLiteral("RaidSix"));
        QCOMPARE(p.copiesPerAccount, 6);
        QCOMPARE(p.mode, LaunchMode::Offline);
        QCOMPARE(p.serverAddress, QStringLiteral("play.test.local:25565"));
        QCOMPARE(p.windowSizeOverride, QSize(640, 360));
        QCOMPARE(p.maxMemOverrideMiB, 1536);
        QVERIFY(p.isolateSaves);
        QVERIFY(p.autoTileWindows);
        QVERIFY(p.autoRestartOnCrash);
    }

    void test_windowTilerGridLayoutMath()
    {
        const QRect screen(0, 0, 1920, 1080);
        for (int count : { 1, 2, 4, 6, 8 }) {
            const QList<QRect> rects = WindowTiler::computeGridRects(screen, count);
            QCOMPARE(rects.size(), count);
            for (int i = 0; i < rects.size(); ++i) {
                QVERIFY(screen.contains(rects.at(i)));
                QVERIFY(rects.at(i).width() > 0 && rects.at(i).height() > 0);
                for (int j = i + 1; j < rects.size(); ++j) {
                    QVERIFY(!rects.at(i).intersects(rects.at(j)));
                }
            }
        }
    }
};

QTEST_GUILESS_MAIN(MultiSessionTest)

#include "MultiSession_test.moc"
