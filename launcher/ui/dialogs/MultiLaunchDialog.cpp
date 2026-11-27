// SPDX-License-Identifier: GPL-3.0-only

#include "MultiLaunchDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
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
    resize(460, 440);

    auto* mainLayout = new QVBoxLayout(this);

    const QString instName = m_instance ? m_instance->name() : tr("Instance");
    auto* headerLabel = new QLabel(tr("Launch multiple concurrent sessions of \"%1\" sharing the same mods and base configuration.").arg(instName), this);
    headerLabel->setWordWrap(true);
    mainLayout->addWidget(headerLabel);

    auto* accountsGroup = new QGroupBox(tr("Accounts"), this);
    auto* accountsLayout = new QVBoxLayout(accountsGroup);

    m_accountList = new QListWidget(accountsGroup);
    m_accountList->setSelectionMode(QAbstractItemView::NoSelection);

    auto* accounts = APPLICATION->accounts();
    const MinecraftAccountPtr defaultAcc = accounts ? accounts->defaultAccount() : nullptr;
    const QString instAccId = (m_instance && m_instance->settings()) ? m_instance->settings()->get("InstanceAccountId").toString() : QString();

    if (accounts && accounts->count() > 0) {
        for (int i = 0; i < accounts->count(); ++i) {
            const MinecraftAccountPtr acc = accounts->at(i);
            if (!acc) {
                continue;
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
        auto* emptyItem = new QListWidgetItem(tr("No accounts configured. Will use default/offline prompt per session."), m_accountList);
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

    m_copiesSpin = new QSpinBox(optionsGroup);
    m_copiesSpin->setRange(1, 16);
    m_copiesSpin->setValue(1);
    m_copiesSpin->setToolTip(tr("Number of sessions to start for each checked account (or total copies if none checked)."));
    optionsForm->addRow(tr("Copies per account:"), m_copiesSpin);

    m_modeCombo = new QComboBox(optionsGroup);
    m_modeCombo->addItem(tr("Normal (Online)"), static_cast<int>(LaunchMode::Normal));
    m_modeCombo->addItem(tr("Offline"), static_cast<int>(LaunchMode::Offline));
    optionsForm->addRow(tr("Launch mode:"), m_modeCombo);

    m_offlineNameEdit = new QLineEdit(optionsGroup);
    m_offlineNameEdit->setPlaceholderText(tr("Optional offline player name"));
    m_offlineNameEdit->setEnabled(false);
    optionsForm->addRow(tr("Offline name:"), m_offlineNameEdit);

    m_delaySpin = new QSpinBox(optionsGroup);
    m_delaySpin->setRange(0, 5000);
    m_delaySpin->setSingleStep(200);
    m_delaySpin->setValue(800);
    m_delaySpin->setSuffix(tr(" ms"));
    m_delaySpin->setToolTip(tr("Delay between starting consecutive sessions to reduce auth/CPU spikes."));
    optionsForm->addRow(tr("Launch interval:"), m_delaySpin);

    mainLayout->addWidget(optionsGroup);

    m_summaryLabel = new QLabel(this);
    mainLayout->addWidget(m_summaryLabel);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_launchBtn = buttonBox->button(QDialogButtonBox::Ok);
    m_launchBtn->setText(tr("Launch Sessions"));
    buttonBox->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    mainLayout->addWidget(buttonBox);

    connect(m_selectAllBtn, &QPushButton::clicked, this, &MultiLaunchDialog::selectAllAccounts);
    connect(m_clearBtn, &QPushButton::clicked, this, &MultiLaunchDialog::clearSelectedAccounts);
    connect(m_accountList, &QListWidget::itemChanged, this, &MultiLaunchDialog::updateSummary);
    connect(m_copiesSpin, qOverload<int>(&QSpinBox::valueChanged), this, &MultiLaunchDialog::updateSummary);
    connect(m_modeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        const bool isOffline = selectedLaunchMode() == LaunchMode::Offline;
        m_offlineNameEdit->setEnabled(isOffline);
    });
    connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateSummary();
}

QList<MinecraftAccountPtr> MultiLaunchDialog::selectedAccounts() const
{
    QList<MinecraftAccountPtr> result;
    auto* accounts = APPLICATION->accounts();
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

void MultiLaunchDialog::updateSummary()
{
    const auto checked = selectedAccounts();
    const int copies = m_copiesSpin->value();
    const int accountCount = checked.isEmpty() ? 1 : static_cast<int>(checked.size());
    const int total = accountCount * copies;

    if (checked.isEmpty()) {
        m_summaryLabel->setText(tr("Total: %1 session(s) using default/prompted account.").arg(total));
    } else {
        m_summaryLabel->setText(
            tr("Total: %1 session(s) across %2 selected account(s) (%3 each).").arg(total).arg(accountCount).arg(copies));
    }
}
