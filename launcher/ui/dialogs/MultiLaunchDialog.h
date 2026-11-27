// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QDialog>
#include <QList>

#include "LaunchMode.h"
#include "minecraft/auth/MinecraftAccount.h"

class BaseInstance;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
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

   private slots:
    void selectAllAccounts();
    void clearSelectedAccounts();
    void updateSummary();

   private:
    BaseInstance* m_instance = nullptr;
    QListWidget* m_accountList = nullptr;
    QPushButton* m_selectAllBtn = nullptr;
    QPushButton* m_clearBtn = nullptr;
    QSpinBox* m_copiesSpin = nullptr;
    QComboBox* m_modeCombo = nullptr;
    QLineEdit* m_offlineNameEdit = nullptr;
    QSpinBox* m_delaySpin = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QPushButton* m_launchBtn = nullptr;
};
