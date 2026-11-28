// SPDX-License-Identifier: GPL-3.0-only

#include "MultiLaunchDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include "Application.h"
#include "BaseInstance.h"
#include "HardwareInfo.h"
#include "minecraft/auth/AccountList.h"
#include "net/SessionProxyManager.h"
#include "settings/SettingsObject.h"

MultiLaunchDialog::MultiLaunchDialog(BaseInstance* instance, QWidget* parent)
    : QDialog(parent)
    , m_instance(instance)
    , m_totalRamMiB(HardwareInfo::totalRamMiB())
    , m_availableRamMiB(HardwareInfo::availableRamMiB())
{
    setWindowTitle(tr("Multi-Account / Multi-Session Launch"));
    resize(560, 790);

    auto* mainLayout = new QVBoxLayout(this);

    const QString instName = m_instance ? m_instance->name() : tr("Instance");
    auto* headerLabel =
        new QLabel(tr("Launch multiple concurrent sessions of \"%1\" sharing the same mods and base configuration.").arg(instName), this);
    headerLabel->setWordWrap(true);
    mainLayout->addWidget(headerLabel);

    auto* presetLayout = new QHBoxLayout();
    presetLayout->addWidget(new QLabel(tr("Preset:"), this));
    m_presetCombo = new QComboBox(this);
    m_presetCombo->setObjectName(QStringLiteral("presetCombo"));
    m_savePresetBtn = new QPushButton(tr("Save"), this);
    m_savePresetBtn->setObjectName(QStringLiteral("savePresetBtn"));
    m_deletePresetBtn = new QPushButton(tr("Delete"), this);
    m_deletePresetBtn->setObjectName(QStringLiteral("deletePresetBtn"));
    presetLayout->addWidget(m_presetCombo, 1);
    presetLayout->addWidget(m_savePresetBtn);
    presetLayout->addWidget(m_deletePresetBtn);
    mainLayout->addLayout(presetLayout);

    auto* accountsGroup = new QGroupBox(tr("Accounts"), this);
    auto* accountsLayout = new QVBoxLayout(accountsGroup);

    m_accountList = new QListWidget(accountsGroup);
    m_accountList->setObjectName(QStringLiteral("accountList"));
    m_accountList->setSelectionMode(QAbstractItemView::NoSelection);

    auto* accounts = APPLICATION_DYN ? APPLICATION_DYN->accounts() : nullptr;
    const MinecraftAccountPtr defaultAcc = accounts ? accounts->defaultAccount() : nullptr;
    const QString instAccId = (m_instance && m_instance->settings()) ? m_instance->settings()->get("InstanceAccountId").toString() : QString();
    bool hasAnyMsaAccount = false;

    if (accounts && accounts->count() > 0) {
        for (int i = 0; i < accounts->count(); ++i) {
            const MinecraftAccountPtr acc = accounts->at(i);
            if (!acc) {
                continue;
            }
            if (acc->accountType() == AccountType::MSA) {
                hasAnyMsaAccount = true;
            }
            QString label = acc->profileName();
            if (label.isEmpty()) {
                label = tr("Unnamed Account");
            }
            label += acc->accountType() == AccountType::Offline ? tr(" (Offline)") : tr(" (MSA)");
            if (acc->isInUse()) {
                label += tr(" [Active]");
            }

            auto* item = new QListWidgetItem(label, m_accountList);
            auto face = acc->getFace();
            item->setIcon(face.isNull() ? QIcon::fromTheme("noaccount") : QIcon(face));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setData(Qt::UserRole, i);

            const bool shouldPrecheck =
                (!instAccId.isEmpty() && acc->profileId() == instAccId) || (instAccId.isEmpty() && acc == defaultAcc);
            item->setCheckState(shouldPrecheck ? Qt::Checked : Qt::Unchecked);
        }
    } else {
        auto* emptyItem = new QListWidgetItem(tr("No accounts configured. Use Demo mode below or add accounts in Settings."), m_accountList);
        emptyItem->setFlags(Qt::NoItemFlags);
    }
    accountsLayout->addWidget(m_accountList);

    auto* selectButtonsLayout = new QHBoxLayout();
    m_selectAllBtn = new QPushButton(tr("Select All"), accountsGroup);
    m_clearBtn = new QPushButton(tr("Clear"), accountsGroup);
    selectButtonsLayout->addWidget(m_selectAllBtn);
    selectButtonsLayout->addWidget(m_clearBtn);
    selectButtonsLayout->addStretch();
    accountsLayout->addLayout(selectButtonsLayout);

    mainLayout->addWidget(accountsGroup);

    auto* optionsGroup = new QGroupBox(tr("Session Options"), this);
    auto* optionsForm = new QFormLayout(optionsGroup);

    m_modeCombo = new QComboBox(optionsGroup);
    m_modeCombo->setObjectName(QStringLiteral("modeCombo"));
    m_modeCombo->addItem(tr("Normal (Online)"), static_cast<int>(LaunchMode::Normal));
    m_modeCombo->addItem(tr("Offline"), static_cast<int>(LaunchMode::Offline));
    m_modeCombo->addItem(tr("Demo (No Account Required)"), static_cast<int>(LaunchMode::Demo));
    if (!accounts || accounts->count() == 0) {
        m_modeCombo->setCurrentIndex(2);
    } else if (!hasAnyMsaAccount) {
        m_modeCombo->setCurrentIndex(1);
    }
    optionsForm->addRow(tr("Launch mode:"), m_modeCombo);

    auto* countWidget = new QWidget(optionsGroup);
    auto* countLayout = new QHBoxLayout(countWidget);
    countLayout->setContentsMargins(0, 0, 0, 0);
    countLayout->setSpacing(10);

    m_copiesSlider = new QSlider(Qt::Horizontal, countWidget);
    m_copiesSlider->setObjectName(QStringLiteral("copiesSlider"));
    m_copiesSlider->setRange(1, 16);
    m_copiesSlider->setValue(1);
    m_copiesSlider->setTickPosition(QSlider::TicksBelow);
    m_copiesSlider->setTickInterval(1);
    m_copiesSlider->setSingleStep(1);
    m_copiesSlider->setPageStep(2);
    m_copiesSlider->setToolTip(tr("Drag to choose how many sessions to launch at once (1 to 16)."));
    m_copiesSlider->setStyleSheet(QStringLiteral(
        "QSlider::groove:horizontal { height: 6px; background: #1e293b; border: 1px solid #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #0ea5e9; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 2px solid #e0f2fe; width: 14px; margin: -5px 0; border-radius: 8px; }"
        "QSlider::handle:horizontal:hover { background: #7dd3fc; }"));

    m_copiesSpin = new QSpinBox(countWidget);
    m_copiesSpin->setObjectName(QStringLiteral("copiesSpin"));
    m_copiesSpin->setRange(1, 16);
    m_copiesSpin->setValue(1);
    m_copiesSpin->setFixedWidth(74);
    m_copiesSpin->setToolTip(tr("Number of sessions to start for each checked account (or total copies for single/offline/demo launch)."));

    countLayout->addWidget(m_copiesSlider, 1);
    countLayout->addWidget(m_copiesSpin);

    m_copiesLabel = new QLabel(tr("Launch count:"), optionsGroup);
    optionsForm->addRow(m_copiesLabel, countWidget);

    m_offlineNameEdit = new QLineEdit(optionsGroup);
    m_offlineNameEdit->setObjectName(QStringLiteral("offlineNameEdit"));
    m_offlineNameEdit->setPlaceholderText(tr("Optional player name (defaults to account or Player)"));
    optionsForm->addRow(tr("Offline / Demo name:"), m_offlineNameEdit);

    m_autoNumberCheck = new QCheckBox(tr("Auto-number multiple copies (Player_1, Player_2...)"), optionsGroup);
    m_autoNumberCheck->setObjectName(QStringLiteral("autoNumberCheck"));
    m_autoNumberCheck->setChecked(true);
    optionsForm->addRow(QString(), m_autoNumberCheck);

    m_serverCombo = new QComboBox(optionsGroup);
    m_serverCombo->setObjectName(QStringLiteral("serverCombo"));
    m_serverCombo->setEditable(true);
    m_serverCombo->setInsertPolicy(QComboBox::NoInsert);
    if (m_serverCombo->lineEdit()) {
        m_serverCombo->lineEdit()->setPlaceholderText(tr("Optional server address (e.g. play.example.com:25565)"));
    }
    if (m_instance) {
        const QList<SavedServerEntry> savedServers = MultiLaunchOptions::loadSavedServers(m_instance->gameRoot());
        for (const SavedServerEntry& srv : savedServers) {
            const QString label = (srv.name == srv.address) ? srv.address : QString("%1 (%2)").arg(srv.name, srv.address);
            m_serverCombo->addItem(label, srv.address);
        }
    }
    m_serverCombo->setCurrentIndex(-1);
    m_serverCombo->setEditText(QString());
    optionsForm->addRow(tr("Server address:"), m_serverCombo);

    m_windowSizeCombo = new QComboBox(optionsGroup);
    m_windowSizeCombo->setObjectName(QStringLiteral("windowSizeCombo"));
    m_windowSizeCombo->addItem(tr("Instance Default"), QSize());
    m_windowSizeCombo->addItem(tr("Compact Multi (640x360)"), QSize(640, 360));
    m_windowSizeCombo->addItem(tr("Classic (854x480)"), QSize(854, 480));
    m_windowSizeCombo->addItem(tr("HD (1280x720)"), QSize(1280, 720));
    optionsForm->addRow(tr("Window size:"), m_windowSizeCombo);

    m_delaySpin = new QSpinBox(optionsGroup);
    m_delaySpin->setRange(0, 5000);
    m_delaySpin->setSingleStep(100);
    m_delaySpin->setValue(400);
    m_delaySpin->setSuffix(tr(" ms"));
    m_delaySpin->setToolTip(tr("Delay between queuing consecutive sessions."));
    optionsForm->addRow(tr("Launch interval:"), m_delaySpin);

    auto* ramRowWidget = new QWidget(optionsGroup);
    auto* ramRowLayout = new QHBoxLayout(ramRowWidget);
    ramRowLayout->setContentsMargins(0, 0, 0, 0);
    m_autoCapRamCheck = new QCheckBox(tr("Auto-cap RAM per session"), ramRowWidget);
    m_autoCapRamCheck->setObjectName(QStringLiteral("autoCapRamCheck"));
    m_ramCapSpin = new QSpinBox(ramRowWidget);
    m_ramCapSpin->setObjectName(QStringLiteral("ramCapSpin"));
    m_ramCapSpin->setRange(512, 65536);
    m_ramCapSpin->setSingleStep(256);
    m_ramCapSpin->setSuffix(tr(" MiB"));
    m_ramCapSpin->setValue(configuredInstanceMaxRamMiB());
    m_ramCapSpin->setEnabled(false);
    ramRowLayout->addWidget(m_autoCapRamCheck, 1);
    ramRowLayout->addWidget(m_ramCapSpin, 0);
    optionsForm->addRow(tr("Memory limit:"), ramRowWidget);

    m_isolateSavesCheck = new QCheckBox(tr("Isolate saves per overlay session (prevent world lock conflicts)"), optionsGroup);
    m_isolateSavesCheck->setObjectName(QStringLiteral("isolateSavesCheck"));
    optionsForm->addRow(QString(), m_isolateSavesCheck);

    m_autoTileCheck = new QCheckBox(tr("Auto-tile launched game windows across screen"), optionsGroup);
    m_autoTileCheck->setObjectName(QStringLiteral("autoTileCheck"));
    optionsForm->addRow(QString(), m_autoTileCheck);

    m_autoRestartCheck = new QCheckBox(tr("Auto-restart crashed sessions (up to 3 retries)"), optionsGroup);
    m_autoRestartCheck->setObjectName(QStringLiteral("autoRestartCheck"));
    optionsForm->addRow(QString(), m_autoRestartCheck);

    mainLayout->addWidget(optionsGroup);

    auto* proxyGroup = new QGroupBox(tr("Custom Proxy (SOCKS5) & Fast Join"), this);
    auto* proxyLayout = new QVBoxLayout(proxyGroup);

    auto* proxyTopRow = new QHBoxLayout();
    m_useProxiesCheck = new QCheckBox(tr("Use custom SOCKS5 proxies per session"), proxyGroup);
    m_useProxiesCheck->setObjectName(QStringLiteral("useProxiesCheck"));
    m_testProxiesBtn = new QPushButton(tr("Test & Sort"), proxyGroup);
    m_testProxiesBtn->setObjectName(QStringLiteral("testProxiesBtn"));
    proxyTopRow->addWidget(m_useProxiesCheck, 1);
    proxyTopRow->addWidget(m_testProxiesBtn);
    proxyLayout->addLayout(proxyTopRow);

    m_proxiesEdit = new QPlainTextEdit(proxyGroup);
    m_proxiesEdit->setObjectName(QStringLiteral("proxiesEdit"));
    m_proxiesEdit->setFixedHeight(68);
    m_proxiesEdit->setPlaceholderText(tr("One proxy per line (SOCKS5 or HTTP): ip:port, user:pass@ip:port, or http://user:pass@ip:port"));
    proxyLayout->addWidget(m_proxiesEdit);

    auto* proxyOptRow = new QHBoxLayout();
    m_sortProxiesCheck = new QCheckBox(tr("Auto-rank fastest first"), proxyGroup);
    m_sortProxiesCheck->setObjectName(QStringLiteral("sortProxiesCheck"));
    m_sortProxiesCheck->setChecked(true);
    m_autoFailoverProxyCheck = new QCheckBox(tr("Auto-switch on block/timeout:"), proxyGroup);
    m_autoFailoverProxyCheck->setObjectName(QStringLiteral("autoFailoverProxyCheck"));
    m_autoFailoverProxyCheck->setChecked(true);
    m_proxyRetriesSpin = new QSpinBox(proxyGroup);
    m_proxyRetriesSpin->setObjectName(QStringLiteral("proxyRetriesSpin"));
    m_proxyRetriesSpin->setRange(0, 5);
    m_proxyRetriesSpin->setValue(3);
    m_proxyRetriesSpin->setSuffix(tr(" retries"));
    proxyOptRow->addWidget(m_sortProxiesCheck);
    proxyOptRow->addWidget(m_autoFailoverProxyCheck);
    proxyOptRow->addWidget(m_proxyRetriesSpin);
    proxyLayout->addLayout(proxyOptRow);

    m_proxyStatusLabel = new QLabel(tr("Proxy disabled. Enable to assign fastest SOCKS5 proxies and skip launch delay."), proxyGroup);
    m_proxyStatusLabel->setObjectName(QStringLiteral("proxyStatusLabel"));
    m_proxyStatusLabel->setStyleSheet(QStringLiteral("color: #94a3b8;"));
    m_proxyStatusLabel->setWordWrap(true);
    proxyLayout->addWidget(m_proxyStatusLabel);

    mainLayout->addWidget(proxyGroup);

    m_ramWarningLabel = new QLabel(this);
    m_ramWarningLabel->setObjectName(QStringLiteral("ramWarningLabel"));
    m_ramWarningLabel->setWordWrap(true);
    mainLayout->addWidget(m_ramWarningLabel);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setWordWrap(true);
    mainLayout->addWidget(m_summaryLabel);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_launchBtn = buttonBox->button(QDialogButtonBox::Ok);
    m_launchBtn->setText(tr("Launch Sessions"));
    buttonBox->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    mainLayout->addWidget(buttonBox);

    connect(m_presetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MultiLaunchDialog::onPresetSelected);
    connect(m_savePresetBtn, &QPushButton::clicked, this, &MultiLaunchDialog::onSavePresetClicked);
    connect(m_deletePresetBtn, &QPushButton::clicked, this, &MultiLaunchDialog::onDeletePresetClicked);

    connect(m_selectAllBtn, &QPushButton::clicked, this, &MultiLaunchDialog::selectAllAccounts);
    connect(m_clearBtn, &QPushButton::clicked, this, &MultiLaunchDialog::clearSelectedAccounts);
    connect(m_accountList, &QListWidget::itemChanged, this, [this] {
        updateModeControls();
        updateRamAutoCap();
        updateSummary();
    });
    connect(m_copiesSlider, &QSlider::valueChanged, this, [this](int value) {
        QSignalBlocker blocker(m_copiesSpin);
        m_copiesSpin->setValue(value);
        updateRamAutoCap();
        updateSummary();
    });
    connect(m_copiesSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        QSignalBlocker blocker(m_copiesSlider);
        m_copiesSlider->setValue(value);
        updateRamAutoCap();
        updateSummary();
    });
    connect(m_modeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateModeControls();
        updateRamAutoCap();
        updateSummary();
    });
    connect(m_offlineNameEdit, &QLineEdit::textChanged, this, &MultiLaunchDialog::updateSummary);
    connect(m_autoNumberCheck, &QCheckBox::toggled, this, &MultiLaunchDialog::updateSummary);
    connect(m_autoCapRamCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_ramCapSpin->setEnabled(checked);
        updateRamAutoCap();
        updateSummary();
    });
    connect(m_ramCapSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MultiLaunchDialog::updateSummary);
    connect(m_serverCombo, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        if (index < 0) {
            return;
        }
        const QString addr = m_serverCombo->itemData(index).toString().trimmed();
        if (!addr.isEmpty()) {
            QSignalBlocker blocker(m_serverCombo);
            m_serverCombo->setEditText(addr);
        }
    });
    connect(m_useProxiesCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (checked && m_delaySpin) {
            m_delaySpin->setValue(0);
        }
        updateProxyControls();
    });
    connect(m_autoFailoverProxyCheck, &QCheckBox::toggled, this, &MultiLaunchDialog::updateProxyControls);
    connect(m_testProxiesBtn, &QPushButton::clicked, this, &MultiLaunchDialog::onTestProxiesClicked);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &MultiLaunchDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    reloadPresets();
    updateModeControls();
    updateProxyControls();
    updateRamAutoCap();
    updateSummary();
}

void MultiLaunchDialog::accept()
{
    QString err;
    const QString server = serverAddress();
    if (!server.isEmpty() && !MultiLaunchOptions::parseServerTarget(server, &err)) {
        QMessageBox::warning(this, tr("Invalid Server Address"), err);
        m_serverCombo->setFocus();
        return;
    }
    if (useCustomProxies()) {
        QStringList invalidLines;
        const QList<CustomProxySpec> parsed = CustomProxySpec::parseList(customProxiesText(), &invalidLines);
        if (!invalidLines.isEmpty()) {
            QMessageBox::warning(this, tr("Invalid Proxy Entry"),
                                 tr("Invalid SOCKS5 proxy line:\n%1").arg(invalidLines.first()));
            m_proxiesEdit->setFocus();
            return;
        }
        if (parsed.isEmpty()) {
            QMessageBox::warning(this, tr("No Proxies Provided"),
                                 tr("Please enter at least one SOCKS5 proxy or disable custom proxies."));
            m_proxiesEdit->setFocus();
            return;
        }
    }
    QDialog::accept();
}

int MultiLaunchDialog::configuredInstanceMaxRamMiB() const
{
    if (m_instance && m_instance->settings()) {
        const int maxMem = m_instance->settings()->get("MaxMemAlloc").toInt();
        if (maxMem > 0) {
            return qMax(512, maxMem);
        }
    }
    return 4096;
}

int MultiLaunchDialog::effectiveSessionCount() const
{
    const int copies = m_copiesSpin ? m_copiesSpin->value() : 1;
    if (selectedLaunchMode() == LaunchMode::Demo) {
        return copies;
    }
    const auto checked = selectedAccounts();
    const int accountCount = checked.isEmpty() ? 1 : static_cast<int>(checked.size());
    return accountCount * copies;
}

QList<MinecraftAccountPtr> MultiLaunchDialog::selectedAccounts() const
{
    QList<MinecraftAccountPtr> result;
    if (selectedLaunchMode() == LaunchMode::Demo) {
        return result;
    }
    auto* accounts = APPLICATION_DYN ? APPLICATION_DYN->accounts() : nullptr;
    if (!accounts) {
        return result;
    }
    for (int row = 0; row < m_accountList->count(); ++row) {
        const auto* item = m_accountList->item(row);
        if (!item || !(item->flags() & Qt::ItemIsUserCheckable) || item->checkState() != Qt::Checked) {
            continue;
        }
        bool ok = false;
        const int idx = item->data(Qt::UserRole).toInt(&ok);
        if (ok && idx >= 0 && idx < accounts->count()) {
            result.append(accounts->at(idx));
        }
    }
    return result;
}

int MultiLaunchDialog::copiesPerAccount() const
{
    return m_copiesSpin->value();
}

LaunchMode MultiLaunchDialog::selectedLaunchMode() const
{
    return static_cast<LaunchMode>(m_modeCombo->currentData().toInt());
}

int MultiLaunchDialog::staggerDelayMs() const
{
    return m_delaySpin->value();
}

QString MultiLaunchDialog::offlineName() const
{
    return m_offlineNameEdit->text().trimmed();
}

bool MultiLaunchDialog::autoNumberOfflineNames() const
{
    return m_autoNumberCheck->isChecked();
}

QSize MultiLaunchDialog::windowSizeOverride() const
{
    return m_windowSizeCombo ? m_windowSizeCombo->currentData().toSize() : QSize();
}

QString MultiLaunchDialog::serverAddress() const
{
    return m_serverCombo ? m_serverCombo->currentText().trimmed() : QString();
}

int MultiLaunchDialog::maxMemOverrideMiB() const
{
    if (m_autoCapRamCheck && m_autoCapRamCheck->isChecked() && m_ramCapSpin) {
        return m_ramCapSpin->value();
    }
    return 0;
}

bool MultiLaunchDialog::isolateSaves() const
{
    return m_isolateSavesCheck && m_isolateSavesCheck->isChecked();
}

bool MultiLaunchDialog::autoTileWindows() const
{
    return m_autoTileCheck && m_autoTileCheck->isChecked();
}

bool MultiLaunchDialog::autoRestartOnCrash() const
{
    return m_autoRestartCheck && m_autoRestartCheck->isChecked();
}

bool MultiLaunchDialog::useCustomProxies() const
{
    return m_useProxiesCheck && m_useProxiesCheck->isChecked();
}

QString MultiLaunchDialog::customProxiesText() const
{
    return m_proxiesEdit ? m_proxiesEdit->toPlainText() : QString();
}

bool MultiLaunchDialog::sortProxiesByLatency() const
{
    return m_sortProxiesCheck && m_sortProxiesCheck->isChecked();
}

bool MultiLaunchDialog::autoFailoverProxy() const
{
    return m_autoFailoverProxyCheck && m_autoFailoverProxyCheck->isChecked();
}

int MultiLaunchDialog::proxyFailoverMaxRetries() const
{
    return m_proxyRetriesSpin ? m_proxyRetriesSpin->value() : 3;
}

MultiLaunchOptions MultiLaunchDialog::options() const
{
    MultiLaunchOptions opts;
    opts.accounts = selectedAccounts();
    opts.copiesPerAccount = copiesPerAccount();
    opts.mode = selectedLaunchMode();
    opts.staggerDelayMs = staggerDelayMs();
    opts.serverAddress = serverAddress();
    opts.targetToJoin = MultiLaunchOptions::parseServerTarget(opts.serverAddress);
    opts.offlineName = offlineName();
    opts.autoNumberOfflineNames = autoNumberOfflineNames();
    opts.windowSizeOverride = windowSizeOverride();
    opts.maxMemOverrideMiB = maxMemOverrideMiB();
    opts.isolateSaves = isolateSaves();
    opts.autoTileWindows = autoTileWindows();
    opts.autoRestartOnCrash = autoRestartOnCrash();
    opts.useCustomProxies = useCustomProxies();
    opts.customProxiesText = customProxiesText();
    opts.sortProxiesByLatency = sortProxiesByLatency();
    opts.autoFailoverProxy = autoFailoverProxy();
    opts.proxyFailoverMaxRetries = proxyFailoverMaxRetries();
    return opts;
}

void MultiLaunchDialog::reloadPresets(const QString& selectName)
{
    QSignalBlocker blocker(m_presetCombo);
    m_presetCombo->clear();
    m_presetCombo->addItem(tr("(Custom / Unsaved)"));
    m_presets.clear();

    if (m_instance) {
        m_presets = MultiLaunchPreset::loadPresets(m_instance->instanceRoot());
        for (const MultiLaunchPreset& preset : m_presets) {
            m_presetCombo->addItem(preset.name, preset.name);
        }
    }

    int targetIdx = 0;
    if (!selectName.isEmpty()) {
        const int found = m_presetCombo->findData(selectName);
        if (found >= 0) {
            targetIdx = found;
        }
    }
    m_presetCombo->setCurrentIndex(targetIdx);

    const bool hasInst = m_instance != nullptr;
    m_savePresetBtn->setEnabled(hasInst);
    m_deletePresetBtn->setEnabled(hasInst && targetIdx > 0);
}

void MultiLaunchDialog::applyPreset(const MultiLaunchPreset& preset)
{
    const int modeIdx = m_modeCombo->findData(static_cast<int>(preset.mode));
    if (modeIdx >= 0) {
        QSignalBlocker mb(m_modeCombo);
        m_modeCombo->setCurrentIndex(modeIdx);
    }

    {
        QSignalBlocker sb(m_copiesSlider);
        QSignalBlocker sp(m_copiesSpin);
        m_copiesSlider->setValue(preset.copiesPerAccount);
        m_copiesSpin->setValue(preset.copiesPerAccount);
    }

    auto* accounts = APPLICATION_DYN ? APPLICATION_DYN->accounts() : nullptr;
    if (accounts) {
        QSignalBlocker lb(m_accountList);
        for (int row = 0; row < m_accountList->count(); ++row) {
            auto* item = m_accountList->item(row);
            if (!item || !(item->flags() & Qt::ItemIsUserCheckable)) {
                continue;
            }
            bool ok = false;
            const int accIdx = item->data(Qt::UserRole).toInt(&ok);
            bool check = false;
            if (ok && accIdx >= 0 && accIdx < accounts->count()) {
                const auto acc = accounts->at(accIdx);
                if (acc && (preset.accountIds.contains(acc->profileId()) || preset.accountIds.contains(acc->internalId()))) {
                    check = true;
                }
            }
            item->setCheckState(check ? Qt::Checked : Qt::Unchecked);
        }
    }

    m_offlineNameEdit->setText(preset.offlineName);
    m_autoNumberCheck->setChecked(preset.autoNumberOfflineNames);
    m_serverCombo->setEditText(preset.serverAddress);
    m_delaySpin->setValue(preset.staggerDelayMs);

    int sizeIdx = 0;
    for (int i = 0; i < m_windowSizeCombo->count(); ++i) {
        if (m_windowSizeCombo->itemData(i).toSize() == preset.windowSizeOverride) {
            sizeIdx = i;
            break;
        }
    }
    m_windowSizeCombo->setCurrentIndex(sizeIdx);

    {
        QSignalBlocker rb(m_autoCapRamCheck);
        QSignalBlocker rsb(m_ramCapSpin);
        const bool hasRamOverride = preset.maxMemOverrideMiB > 0;
        m_autoCapRamCheck->setChecked(hasRamOverride);
        m_ramCapSpin->setEnabled(hasRamOverride);
        m_ramCapSpin->setValue(hasRamOverride ? preset.maxMemOverrideMiB : configuredInstanceMaxRamMiB());
    }

    m_isolateSavesCheck->setChecked(preset.isolateSaves);
    m_autoTileCheck->setChecked(preset.autoTileWindows);
    m_autoRestartCheck->setChecked(preset.autoRestartOnCrash);
    {
        QSignalBlocker pb(m_useProxiesCheck);
        m_useProxiesCheck->setChecked(preset.useCustomProxies);
    }
    m_proxiesEdit->setPlainText(preset.customProxiesText);
    m_sortProxiesCheck->setChecked(preset.sortProxiesByLatency);
    m_autoFailoverProxyCheck->setChecked(preset.autoFailoverProxy);
    m_proxyRetriesSpin->setValue(qBound(0, preset.proxyFailoverMaxRetries, 5));

    updateModeControls();
    updateProxyControls();
    updateSummary();
}

void MultiLaunchDialog::onPresetSelected(int index)
{
    m_deletePresetBtn->setEnabled(m_instance != nullptr && index > 0);
    if (index <= 0 || index - 1 >= m_presets.size()) {
        return;
    }
    applyPreset(m_presets.at(index - 1));
}

void MultiLaunchDialog::onSavePresetClicked()
{
    if (!m_instance) {
        return;
    }
    const QString suggested =
        m_presetCombo->currentIndex() > 0 ? m_presetCombo->currentText() : QString("Multi-%1").arg(effectiveSessionCount());
    bool ok = false;
    const QString rawName =
        QInputDialog::getText(this, tr("Save Multi-Launch Preset"), tr("Preset name:"), QLineEdit::Normal, suggested, &ok);
    if (!ok) {
        return;
    }
    const QString cleanName = MultiLaunchPreset::sanitizePresetName(rawName);
    if (cleanName.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid Preset Name"), tr("Please enter a valid non-empty preset name."));
        return;
    }

    const MultiLaunchPreset preset = MultiLaunchPreset::fromOptions(cleanName, options());
    bool replaced = false;
    for (int i = 0; i < m_presets.size(); ++i) {
        if (m_presets.at(i).name.compare(cleanName, Qt::CaseInsensitive) == 0) {
            m_presets[i] = preset;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_presets.append(preset);
    }

    if (!MultiLaunchPreset::savePresets(m_instance->instanceRoot(), m_presets)) {
        QMessageBox::warning(this, tr("Save Failed"), tr("Could not write preset configuration file."));
        return;
    }
    reloadPresets(cleanName);
}

void MultiLaunchDialog::onDeletePresetClicked()
{
    if (!m_instance || m_presetCombo->currentIndex() <= 0) {
        return;
    }
    const int presetIdx = m_presetCombo->currentIndex() - 1;
    if (presetIdx < 0 || presetIdx >= m_presets.size()) {
        return;
    }
    m_presets.removeAt(presetIdx);
    MultiLaunchPreset::savePresets(m_instance->instanceRoot(), m_presets);
    reloadPresets();
}

void MultiLaunchDialog::selectAllAccounts()
{
    for (int row = 0; row < m_accountList->count(); ++row) {
        auto* item = m_accountList->item(row);
        if (item && (item->flags() & Qt::ItemIsUserCheckable)) {
            item->setCheckState(Qt::Checked);
        }
    }
}

void MultiLaunchDialog::clearSelectedAccounts()
{
    for (int row = 0; row < m_accountList->count(); ++row) {
        auto* item = m_accountList->item(row);
        if (item && (item->flags() & Qt::ItemIsUserCheckable)) {
            item->setCheckState(Qt::Unchecked);
        }
    }
}

void MultiLaunchDialog::updateModeControls()
{
    const LaunchMode mode = selectedLaunchMode();
    const bool isDemo = mode == LaunchMode::Demo;
    const bool isOffline = mode == LaunchMode::Offline;

    m_accountList->setEnabled(!isDemo);
    m_selectAllBtn->setEnabled(!isDemo);
    m_clearBtn->setEnabled(!isDemo);

    bool hasCheckedOfflineAccount = false;
    if (!isDemo) {
        const auto checked = selectedAccounts();
        for (const auto& acc : checked) {
            if (acc && acc->accountType() == AccountType::Offline) {
                hasCheckedOfflineAccount = true;
                break;
            }
        }
    }

    const bool allowNameOptions = isDemo || isOffline || hasCheckedOfflineAccount;
    m_offlineNameEdit->setEnabled(allowNameOptions);
    m_autoNumberCheck->setEnabled(allowNameOptions);

    if (isDemo) {
        m_offlineNameEdit->setPlaceholderText(tr("Optional demo player name (defaults to Player)"));
    } else {
        m_offlineNameEdit->setPlaceholderText(tr("Optional offline player name (defaults to account or Player)"));
    }
}

void MultiLaunchDialog::updateProxyControls()
{
    const bool enabled = useCustomProxies();
    m_proxiesEdit->setEnabled(enabled);
    m_testProxiesBtn->setEnabled(enabled);
    m_sortProxiesCheck->setEnabled(enabled);
    m_autoFailoverProxyCheck->setEnabled(enabled);
    m_proxyRetriesSpin->setEnabled(enabled && autoFailoverProxy());
    if (!enabled && m_proxyStatusLabel) {
        m_proxyStatusLabel->setText(tr("Proxy disabled. Enable to assign fastest SOCKS5 proxies and skip launch delay."));
        m_proxyStatusLabel->setStyleSheet(QStringLiteral("color: #94a3b8;"));
    } else if (enabled && m_proxyStatusLabel && m_proxiesEdit->toPlainText().trimmed().isEmpty()) {
        m_proxyStatusLabel->setText(tr("Enter SOCKS5 proxies above and click Test & Sort to rank by latency."));
        m_proxyStatusLabel->setStyleSheet(QStringLiteral("color: #38bdf8;"));
    }
}

void MultiLaunchDialog::onTestProxiesClicked()
{
    QStringList invalidLines;
    const QList<CustomProxySpec> parsed = CustomProxySpec::parseList(customProxiesText(), &invalidLines);
    if (!invalidLines.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid Proxy Entry"), tr("Invalid SOCKS5 proxy line:\n%1").arg(invalidLines.first()));
        return;
    }
    if (parsed.isEmpty()) {
        QMessageBox::information(this, tr("No Proxies"), tr("Please enter at least one SOCKS5 proxy first."));
        return;
    }

    m_testProxiesBtn->setEnabled(false);
    m_proxyStatusLabel->setText(tr("Probing %1 proxy server(s)...").arg(parsed.size()));
    m_proxyStatusLabel->setStyleSheet(QStringLiteral("color: #38bdf8;"));
    QApplication::processEvents();

    const MinecraftTarget::Ptr target = MultiLaunchOptions::parseServerTarget(serverAddress());
    const QString targetHost = target ? target->address : QString();
    const quint16 targetPort = target ? target->port : 25565;

    const QList<ProxyProbeResult> probed = SessionProxyManager::probeAndSortSync(parsed, targetHost, targetPort, 2500);
    int reachableCount = 0;
    int fastestMs = -1;
    QStringList sortedLines;
    for (const ProxyProbeResult& item : probed) {
        sortedLines.append(item.proxy.toLine(true));
        if (item.reachable) {
            ++reachableCount;
            if (fastestMs < 0 || item.latencyMs < fastestMs) {
                fastestMs = item.latencyMs;
            }
        }
    }
    m_proxiesEdit->setPlainText(sortedLines.join('\n'));
    m_testProxiesBtn->setEnabled(true);

    if (reachableCount == 0) {
        m_proxyStatusLabel->setText(tr("0/%1 reachable. Check proxy host/port or firewall.").arg(probed.size()));
        m_proxyStatusLabel->setStyleSheet(QStringLiteral("color: #f59e0b; font-weight: bold;"));
    } else {
        m_proxyStatusLabel->setText(tr("Sorted %1/%2 reachable (fastest: %3 ms).").arg(reachableCount).arg(probed.size()).arg(fastestMs));
        m_proxyStatusLabel->setStyleSheet(QStringLiteral("color: #22c55e; font-weight: bold;"));
    }
}

void MultiLaunchDialog::updateRamAutoCap()
{
    if (!m_autoCapRamCheck || !m_autoCapRamCheck->isChecked() || !m_ramCapSpin) {
        return;
    }
    const int recommended = MultiLaunchOptions::recommendedSafeSessionRamMiB(m_totalRamMiB, m_availableRamMiB, effectiveSessionCount(),
                                                                            configuredInstanceMaxRamMiB());
    QSignalBlocker blocker(m_ramCapSpin);
    m_ramCapSpin->setValue(recommended);
}

void MultiLaunchDialog::updateSummary()
{
    const LaunchMode mode = selectedLaunchMode();
    const auto checked = selectedAccounts();
    const int copies = m_copiesSpin->value();
    const int totalSessions = effectiveSessionCount();

    if (m_copiesLabel) {
        m_copiesLabel->setText(checked.size() > 1 ? tr("Copies per account:") : tr("Launch count:"));
    }

    const int perSessionMiB = (m_autoCapRamCheck && m_autoCapRamCheck->isChecked() && m_ramCapSpin) ? m_ramCapSpin->value()
                                                                                                     : configuredInstanceMaxRamMiB();
    const uint64_t estimatedMiB = static_cast<uint64_t>(totalSessions) * static_cast<uint64_t>(perSessionMiB);
    const bool overBudget = MultiLaunchOptions::computeRamBudgetWarning(m_availableRamMiB, m_totalRamMiB, totalSessions, perSessionMiB);
    if (m_ramWarningLabel) {
        if (overBudget) {
            m_ramWarningLabel->setText(
                tr("RAM Warning: %1 sessions x %2 MiB = %3 MiB may exceed safe memory (Free: %4 MiB / Total: %5 MiB).")
                    .arg(totalSessions)
                    .arg(perSessionMiB)
                    .arg(estimatedMiB)
                    .arg(m_availableRamMiB)
                    .arg(m_totalRamMiB));
            m_ramWarningLabel->setStyleSheet(QStringLiteral("color: #f59e0b; font-weight: bold;"));
        } else {
            m_ramWarningLabel->setText(tr("Estimated RAM: %1 MiB (%2 MiB/session) | Free: %3 MiB / Total: %4 MiB")
                                           .arg(estimatedMiB)
                                           .arg(perSessionMiB)
                                           .arg(m_availableRamMiB)
                                           .arg(m_totalRamMiB));
            m_ramWarningLabel->setStyleSheet(QStringLiteral("color: #94a3b8;"));
        }
    }

    if (mode == LaunchMode::Demo) {
        const QString base = offlineName().isEmpty() ? QStringLiteral("Player") : offlineName();
        QString extra;
        if (copies > 1 && autoNumberOfflineNames()) {
            extra = tr(" (%1_1 .. %1_%2)").arg(base).arg(copies);
        }
        m_summaryLabel->setText(tr("Total: %1 Demo session(s)%2.").arg(copies).arg(extra));
        return;
    }

    const int accountCount = checked.isEmpty() ? 1 : static_cast<int>(checked.size());

    if (checked.isEmpty()) {
        if (mode == LaunchMode::Offline) {
            const QString base = offlineName().isEmpty() ? QStringLiteral("Player") : offlineName();
            QString extra;
            if (copies > 1 && autoNumberOfflineNames()) {
                extra = tr(" (%1_1 .. %1_%2)").arg(base).arg(copies);
            }
            m_summaryLabel->setText(tr("Total: %1 Offline session(s) using default/selected account%2.").arg(totalSessions).arg(extra));
        } else {
            m_summaryLabel->setText(tr("Total: %1 session(s) using default/prompted account.").arg(totalSessions));
        }
    } else if (checked.size() == 1) {
        const QString name = checked.front()->profileName().isEmpty() ? tr("Selected Account") : checked.front()->profileName();
        m_summaryLabel->setText(tr("Total: %1 session(s) on account \"%2\".").arg(totalSessions).arg(name));
    } else {
        m_summaryLabel->setText(
            tr("Total: %1 session(s) across %2 selected account(s) (%3 each).").arg(totalSessions).arg(accountCount).arg(copies));
    }
}
