// SPDX-License-Identifier: GPL-3.0-only

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QSlider>
#include <QSpinBox>
#include <QTest>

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
};

QTEST_MAIN(MultiLaunchDialogTest)

#include "MultiLaunchDialog_test.moc"
