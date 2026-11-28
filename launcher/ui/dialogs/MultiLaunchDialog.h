// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QDialog>
#include <QList>
#include <QSize>
#include <cstdint>

#include "LaunchMode.h"
#include "launch/MultiLaunchOptions.h"
#include "minecraft/auth/MinecraftAccount.h"

class BaseInstance;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;

class MultiLaunchDialog : public QDialog {
    Q_OBJECT

   public:
    explicit MultiLaunchDialog(BaseInstance* instance, QWidget* parent = nullptr);
    ~MultiLaunchDialog() override = default;

    QList<MinecraftAccountPtr> selectedAccounts() const;
    int copiesPerAccount() const;
    LaunchMode selectedLaunchMode() const;
    int staggerDelayMs() const;
    QString offlineName() const;
    bool autoNumberOfflineNames() const;
    QSize windowSizeOverride() const;
    QString serverAddress() const;
    int maxMemOverrideMiB() const;
    bool isolateSaves() const;
    bool autoTileWindows() const;
    bool autoRestartOnCrash() const;
    bool useCustomProxies() const;
    QString customProxiesText() const;
    bool sortProxiesByLatency() const;
    bool autoFailoverProxy() const;
    int proxyFailoverMaxRetries() const;
    MultiLaunchOptions options() const;

   public slots:
    void accept() override;

   private slots:
    void selectAllAccounts();
    void clearSelectedAccounts();
    void onPresetSelected(int index);
    void onSavePresetClicked();
    void onDeletePresetClicked();
    void updateModeControls();
    void updateProxyControls();
    void onTestProxiesClicked();
    void updateRamAutoCap();
    void updateSummary();

   private:
    void reloadPresets(const QString& selectName = QString());
    void applyPreset(const MultiLaunchPreset& preset);
    int effectiveSessionCount() const;
    int configuredInstanceMaxRamMiB() const;

    BaseInstance* m_instance = nullptr;
    QComboBox* m_presetCombo = nullptr;
    QPushButton* m_savePresetBtn = nullptr;
    QPushButton* m_deletePresetBtn = nullptr;
    QList<MultiLaunchPreset> m_presets;

    QListWidget* m_accountList = nullptr;
    QPushButton* m_selectAllBtn = nullptr;
    QPushButton* m_clearBtn = nullptr;
    QLabel* m_copiesLabel = nullptr;
    QSlider* m_copiesSlider = nullptr;
    QSpinBox* m_copiesSpin = nullptr;
    QComboBox* m_modeCombo = nullptr;
    QLineEdit* m_offlineNameEdit = nullptr;
    QCheckBox* m_autoNumberCheck = nullptr;
    QComboBox* m_serverCombo = nullptr;
    QComboBox* m_windowSizeCombo = nullptr;
    QSpinBox* m_delaySpin = nullptr;
    QCheckBox* m_useProxiesCheck = nullptr;
    QPlainTextEdit* m_proxiesEdit = nullptr;
    QPushButton* m_testProxiesBtn = nullptr;
    QCheckBox* m_sortProxiesCheck = nullptr;
    QCheckBox* m_autoFailoverProxyCheck = nullptr;
    QSpinBox* m_proxyRetriesSpin = nullptr;
    QLabel* m_proxyStatusLabel = nullptr;
    QCheckBox* m_autoCapRamCheck = nullptr;
    QSpinBox* m_ramCapSpin = nullptr;
    QCheckBox* m_isolateSavesCheck = nullptr;
    QCheckBox* m_autoTileCheck = nullptr;
    QCheckBox* m_autoRestartCheck = nullptr;
    QLabel* m_ramWarningLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QPushButton* m_launchBtn = nullptr;

    uint64_t m_totalRamMiB = 0;
    uint64_t m_availableRamMiB = 0;
};
