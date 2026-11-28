// SPDX-License-Identifier: GPL-3.0-only

#include "MultiLaunchDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include "Application.h"
#include "BaseInstance.h"
#include "minecraft/auth/AccountList.h"
#include "settings/SettingsObject.h"

MultiLaunchDialog::MultiLaunchDialog(BaseInstance* instance, QWidget* parent)
    : QDialog(parent), m_instance(instance)
{
    setWindowTitle(tr("Multi-Account / Multi-Session Launch"));
    resize(490, 510);

    auto* mainLayout = new QVBoxLayout(this);

    const QString instName = m_instance ? m_instance->name() : tr("Instance");
    auto* headerLabel =
        new QLabel(tr("Launch multiple concurrent sessions of \"%1\" sharing the same mods and base configuration.").arg(instName), this);
    headerLabel->setWordWrap(true);
    mainLayout->addWidget(headerLabel);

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

    mainLayout->addWidget(optionsGroup);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setWordWrap(true);
    mainLayout->addWidget(m_summaryLabel);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_launchBtn = buttonBox->button(QDialogButtonBox::Ok);
    m_launchBtn->setText(tr("Launch Sessions"));
    buttonBox->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    mainLayout->addWidget(buttonBox);

    connect(m_selectAllBtn, &QPushButton::clicked, this, &MultiLaunchDialog::selectAllAccounts);
    connect(m_clearBtn, &QPushButton::clicked, this, &MultiLaunchDialog::clearSelectedAccounts);
    connect(m_accountList, &QListWidget::itemChanged, this, [this] {
        updateModeControls();
        updateSummary();
    });
    connect(m_copiesSlider, &QSlider::valueChanged, this, [this](int value) {
        QSignalBlocker blocker(m_copiesSpin);
        m_copiesSpin->setValue(value);
        updateSummary();
    });
    connect(m_copiesSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        QSignalBlocker blocker(m_copiesSlider);
        m_copiesSlider->setValue(value);
        updateSummary();
    });
    connect(m_modeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        updateModeControls();
        updateSummary();
    });
    connect(m_offlineNameEdit, &QLineEdit::textChanged, this, &MultiLaunchDialog::updateSummary);
    connect(m_autoNumberCheck, &QCheckBox::toggled, this, &MultiLaunchDialog::updateSummary);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateModeControls();
    updateSummary();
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

void MultiLaunchDialog::updateSummary()
{
    const LaunchMode mode = selectedLaunchMode();
    const auto checked = selectedAccounts();
    const int copies = m_copiesSpin->value();

    if (m_copiesLabel) {
        m_copiesLabel->setText(checked.size() > 1 ? tr("Copies per account:") : tr("Launch count:"));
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
    const int total = accountCount * copies;

    if (checked.isEmpty()) {
        if (mode == LaunchMode::Offline) {
            const QString base = offlineName().isEmpty() ? QStringLiteral("Player") : offlineName();
            QString extra;
            if (copies > 1 && autoNumberOfflineNames()) {
                extra = tr(" (%1_1 .. %1_%2)").arg(base).arg(copies);
            }
            m_summaryLabel->setText(tr("Total: %1 Offline session(s) using default/selected account%2.").arg(total).arg(extra));
        } else {
            m_summaryLabel->setText(tr("Total: %1 session(s) using default/prompted account.").arg(total));
        }
    } else if (checked.size() == 1) {
        const QString name = checked.front()->profileName().isEmpty() ? tr("Selected Account") : checked.front()->profileName();
        m_summaryLabel->setText(tr("Total: %1 session(s) on account \"%2\".").arg(total).arg(name));
    } else {
        m_summaryLabel->setText(
            tr("Total: %1 session(s) across %2 selected account(s) (%3 each).").arg(total).arg(accountCount).arg(copies));
    }
}
