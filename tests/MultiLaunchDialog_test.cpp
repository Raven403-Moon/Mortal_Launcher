// SPDX-License-Identifier: GPL-3.0-only

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>

#include "FileSystem.h"
#include "minecraft/MinecraftInstance.h"
#include "settings/INISettingsObject.h"
#include "ui/dialogs/MultiLaunchDialog.h"

class MultiLaunchDialogTest : public QObject {
    Q_OBJECT

   private slots:
    void test_sliderSpinSyncAndDemoOfflineModes()
    {
        MultiLaunchDialog dlg(nullptr);

        auto* slider = dlg.findChild<QSlider*>("copiesSlider");
        auto* spin = dlg.findChild<QSpinBox*>("copiesSpin");
        auto* modeCombo = dlg.findChild<QComboBox*>("modeCombo");
        auto* offlineEdit = dlg.findChild<QLineEdit*>("offlineNameEdit");
        auto* autoNumber = dlg.findChild<QCheckBox*>("autoNumberCheck");
        auto* accountList = dlg.findChild<QListWidget*>("accountList");
        auto* windowSizeCombo = dlg.findChild<QComboBox*>("windowSizeCombo");

        QVERIFY(slider != nullptr);
        QVERIFY(spin != nullptr);
        QVERIFY(modeCombo != nullptr);
        QVERIFY(offlineEdit != nullptr);
        QVERIFY(autoNumber != nullptr);
        QVERIFY(accountList != nullptr);
        QVERIFY(windowSizeCombo != nullptr);
        QVERIFY(!dlg.windowSizeOverride().isValid());

        const int compactIdx = windowSizeCombo->findData(QSize(640, 360));
        QVERIFY(compactIdx >= 0);
        windowSizeCombo->setCurrentIndex(compactIdx);
        QCOMPARE(dlg.windowSizeOverride(), QSize(640, 360));

        QCOMPARE(slider->minimum(), 1);
        QCOMPARE(slider->maximum(), 16);
        QCOMPARE(spin->minimum(), 1);
        QCOMPARE(spin->maximum(), 16);
        QCOMPARE(dlg.copiesPerAccount(), 1);
        QVERIFY(dlg.autoNumberOfflineNames());

        // Without configured Application accounts, dialog defaults to Demo mode.
        QCOMPARE(dlg.selectedLaunchMode(), LaunchMode::Demo);
        QVERIFY(!accountList->isEnabled());
        QVERIFY(offlineEdit->isEnabled());
        QVERIFY(autoNumber->isEnabled());

        // Dragging slider updates spinbox and copiesPerAccount.
        slider->setValue(7);
        QCOMPARE(spin->value(), 7);
        QCOMPARE(dlg.copiesPerAccount(), 7);

        // Changing spinbox updates slider symmetrically.
        spin->setValue(12);
        QCOMPARE(slider->value(), 12);
        QCOMPARE(dlg.copiesPerAccount(), 12);

        // Offline mode enables account list + name/numbering controls.
        const int offlineIdx = modeCombo->findData(static_cast<int>(LaunchMode::Offline));
        QVERIFY(offlineIdx >= 0);
        modeCombo->setCurrentIndex(offlineIdx);
        QCOMPARE(dlg.selectedLaunchMode(), LaunchMode::Offline);
        QVERIFY(accountList->isEnabled());
        QVERIFY(offlineEdit->isEnabled());
        QVERIFY(autoNumber->isEnabled());

        offlineEdit->setText("TestAlt");
        QCOMPARE(dlg.offlineName(), QString("TestAlt"));

        autoNumber->setChecked(false);
        QVERIFY(!dlg.autoNumberOfflineNames());

        // Normal mode without offline accounts disables offline-specific name fields.
        const int normalIdx = modeCombo->findData(static_cast<int>(LaunchMode::Normal));
        QVERIFY(normalIdx >= 0);
        modeCombo->setCurrentIndex(normalIdx);
        QCOMPARE(dlg.selectedLaunchMode(), LaunchMode::Normal);
        QVERIFY(accountList->isEnabled());
        QVERIFY(!offlineEdit->isEnabled());
        QVERIFY(!autoNumber->isEnabled());
    }

    void test_ramCapTogglesServerAndPresets()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto globalSettings = std::make_unique<INISettingsObject>(FS::PathCombine(tempDir.path(), "global.cfg"));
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

        const QString instRoot = FS::PathCombine(tempDir.path(), "dlg_inst");
        QVERIFY(FS::ensureFolderPathExists(instRoot));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, "instance.cfg"));
        MinecraftInstance inst(globalSettings.get(), std::move(instSettings), instRoot);

        // Save a preset on disk and verify MultiLaunchDialog loads & applies it cleanly.
        MultiLaunchPreset preset;
        preset.name = QStringLiteral("Arena-4");
        preset.copiesPerAccount = 4;
        preset.mode = LaunchMode::Demo;
        preset.serverAddress = QStringLiteral("arena.example.org:25565");
        preset.windowSizeOverride = QSize(640, 360);
        preset.maxMemOverrideMiB = 1024;
        preset.isolateSaves = true;
        preset.autoTileWindows = true;
        preset.autoRestartOnCrash = true;
        preset.useCustomProxies = true;
        preset.customProxiesText = QStringLiteral("127.0.0.1:1080\nsocks5://alice:pw@127.0.0.1:1081");
        preset.proxyFailoverMaxRetries = 4;
        QVERIFY(MultiLaunchPreset::savePresets(instRoot, { preset }));

        MultiLaunchDialog dlg(&inst);
        auto* presetCombo = dlg.findChild<QComboBox*>("presetCombo");
        auto* serverCombo = dlg.findChild<QComboBox*>("serverCombo");
        auto* autoCapCheck = dlg.findChild<QCheckBox*>("autoCapRamCheck");
        auto* ramCapSpin = dlg.findChild<QSpinBox*>("ramCapSpin");
        auto* isolateCheck = dlg.findChild<QCheckBox*>("isolateSavesCheck");
        auto* tileCheck = dlg.findChild<QCheckBox*>("autoTileCheck");
        auto* restartCheck = dlg.findChild<QCheckBox*>("autoRestartCheck");
        auto* useProxiesCheck = dlg.findChild<QCheckBox*>("useProxiesCheck");
        auto* proxiesEdit = dlg.findChild<QPlainTextEdit*>("proxiesEdit");

        QVERIFY(presetCombo != nullptr);
        QVERIFY(serverCombo != nullptr);
        QVERIFY(autoCapCheck != nullptr);
        QVERIFY(ramCapSpin != nullptr);
        QVERIFY(isolateCheck != nullptr);
        QVERIFY(tileCheck != nullptr);
        QVERIFY(restartCheck != nullptr);
        QVERIFY(useProxiesCheck != nullptr);
        QVERIFY(proxiesEdit != nullptr);

        const int arenaIdx = presetCombo->findData(QStringLiteral("Arena-4"));
        QVERIFY(arenaIdx > 0);
        presetCombo->setCurrentIndex(arenaIdx);

        QCOMPARE(dlg.copiesPerAccount(), 4);
        QCOMPARE(dlg.selectedLaunchMode(), LaunchMode::Demo);
        QCOMPARE(dlg.serverAddress(), QStringLiteral("arena.example.org:25565"));
        QCOMPARE(dlg.windowSizeOverride(), QSize(640, 360));
        QCOMPARE(dlg.maxMemOverrideMiB(), 1024);
        QVERIFY(dlg.isolateSaves());
        QVERIFY(dlg.autoTileWindows());
        QVERIFY(dlg.autoRestartOnCrash());
        QVERIFY(dlg.useCustomProxies());
        QCOMPARE(dlg.proxyFailoverMaxRetries(), 4);
        // Preset save strips credentials from customProxiesText
        QVERIFY(!dlg.customProxiesText().contains(QStringLiteral("alice")));
        QVERIFY(dlg.customProxiesText().contains(QStringLiteral("127.0.0.1:1081")));

        const MultiLaunchOptions opts = dlg.options();
        QVERIFY(opts.targetToJoin != nullptr);
        QCOMPARE(opts.targetToJoin->address, QStringLiteral("arena.example.org"));
        QCOMPARE(opts.targetToJoin->port, quint16(25565));

        autoCapCheck->setChecked(false);
        QCOMPARE(dlg.maxMemOverrideMiB(), 0);
        QVERIFY(!ramCapSpin->isEnabled());

        useProxiesCheck->setChecked(false);
        QVERIFY(!proxiesEdit->isEnabled());
        useProxiesCheck->setChecked(true);
        QVERIFY(proxiesEdit->isEnabled());
        QCOMPARE(dlg.staggerDelayMs(), 0);
    }
};

QTEST_MAIN(MultiLaunchDialogTest)

#include "MultiLaunchDialog_test.moc"
