// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022 Jamie Mansfield <jmansfield@cadixdev.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#pragma once

#include <QFrame>
#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QPoint>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QWidget>

#include "BaseInstance.h"
#include "launch/LaunchTask.h"
#include "ui/pages/BasePage.h"

namespace Ui {
class LogPage;
}
class LogView;
class QCloseEvent;
class QLabel;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTextCharFormat;
class QTimer;
class QToolButton;

class LogFormatProxyModel : public QSortFilterProxyModel {
   public:
    LogFormatProxyModel(QObject* parent = nullptr) : QSortFilterProxyModel(parent) {}
    QVariant data(const QModelIndex& index, int role) const override;
    QFont getFont() const { return m_font; }
    void setFont(QFont font) { m_font = font; }
    QString filterText() const { return m_filterText; }
    void setFilterText(const QString& text);
    QModelIndex find(const QModelIndex& start, const QString& value, bool reverse) const;

   protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

   private:
    QFont m_font;
    QString m_filterText;
};

class SessionLogPane : public QFrame {
    Q_OBJECT

   public:
    explicit SessionLogPane(LaunchTask* task, const QFont& font, QWidget* parent = nullptr);

    LaunchTask* task() const { return m_task.data(); }
    LogView* logView() const { return m_logView; }
    LogFormatProxyModel* proxyModel() const { return m_proxy; }

    void setFont(const QFont& font);
    void setFocused(bool focused);
    void setDetached(bool detached);
    bool isDetached() const { return m_detached; }
    void setFilterText(const QString& text);
    void updateState();
    void refreshMetrics();

    static QString formatDuration(qint64 totalSeconds);

   signals:
    void focusRequested(SessionLogPane* pane);
    void expandRequested(LaunchTask* task);
    void focusGameRequested(LaunchTask* task);
    void detachRequested(SessionLogPane* pane, const QPoint& globalPos);
    void dockRequested(SessionLogPane* pane);
    void saveRequested(LaunchTask* task);
    void killRequested(LaunchTask* task);
    void closeRequested(LaunchTask* task);

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    void updateStyle();

    QPointer<LaunchTask> m_task;
    shared_qobject_ptr<LogModel> m_model;
    LogFormatProxyModel* m_proxy = nullptr;
    QFrame* m_headerBar = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_metricsLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QToolButton* m_gameBtn = nullptr;
    QToolButton* m_detachBtn = nullptr;
    QToolButton* m_focusBtn = nullptr;
    QToolButton* m_saveBtn = nullptr;
    QToolButton* m_killBtn = nullptr;
    QToolButton* m_closeBtn = nullptr;
    LogView* m_logView = nullptr;
    bool m_focused = false;
    bool m_detached = false;
    bool m_draggingHeader = false;
    QPoint m_dragStartGlobal;
};

class DetachedLogWindow : public QMainWindow {
    Q_OBJECT

   public:
    explicit DetachedLogWindow(SessionLogPane* pane, const QString& instanceName, QWidget* parent = nullptr);
    ~DetachedLogWindow() override = default;

    SessionLogPane* pane() const { return m_pane; }
    void prepareForDestroy();
    SessionLogPane* releasePane(QWidget* newParent);

   signals:
    void dockRequested(SessionLogPane* pane);

   protected:
    void closeEvent(QCloseEvent* event) override;

   private:
    SessionLogPane* m_pane = nullptr;
    QPushButton* m_dockBtn = nullptr;
    bool m_closingWithoutDock = false;
};

class LogPage : public QWidget, public BasePage {
    Q_OBJECT

   public:
    struct GridDimensions {
        int rows = 1;
        int cols = 1;
    };

    explicit LogPage(BaseInstance* instance, QWidget* parent = 0);
    virtual ~LogPage();
    virtual QString displayName() const override { return tr("Minecraft Log"); }
    virtual QIcon icon() const override { return QIcon::fromTheme("log"); }
    virtual QString id() const override { return "console"; }
    virtual bool apply() override;
    virtual QString helpPage() const override { return "Minecraft-Logs"; }
    virtual bool shouldDisplay() const override;
    void retranslate() override;

    static GridDimensions computeSplitGrid(int paneCount);
    bool isSplitViewActive() const;
    void setSplitViewEnabled(bool enabled);
    int paneCount() const { return m_panes.size(); }
    int detachedCount() const { return m_detachedWindows.size(); }
    QList<SessionLogPane*> panes() const { return m_panes; }
    QList<SessionLogPane*> allPanes() const;
    bool detachSession(LaunchTask* proc);
    bool reattachSession(LaunchTask* proc);
    bool isSessionDetached(LaunchTask* proc) const;
    QStringList saveAllSessionLogs(const QString& targetDir) const;

   private slots:
    void on_btnPaste_clicked();
    void on_btnCopy_clicked();
    void on_btnClear_clicked();
    void on_btnSaveLogs_clicked();
    void on_btnBottom_clicked();

    void on_trackLogCheckbox_clicked(bool checked);
    void on_wrapCheckbox_clicked(bool checked);
    void on_colorCheckbox_clicked(bool checked);

    void on_findButton_clicked();
    void findActivated();
    void findNextActivated();
    void findPreviousActivated();

    void onInstanceLaunchTaskChanged(LaunchTask* proc);
    void onLaunchTaskAdded(LaunchTask* proc);
    void onLaunchTaskRemoved(LaunchTask* proc);
    void onSessionTabChanged(int index);
    void onSessionTabCloseRequested(int index);
    void onKillSessionClicked();
    void onTileWindowsClicked();
    void applyKeywordFilter();
    void refreshPaneMetrics();

   private:
    void modelStateToUI();
    void UIToModelState();
    void setInstanceLaunchTaskChanged(LaunchTask* proc, bool initial);
    void addSessionTab(LaunchTask* proc, bool selectTab);
    void updateSessionTab(int index);
    int findSessionTabIndex(LaunchTask* proc) const;
    SessionLogPane* findDockedPane(LaunchTask* proc) const;
    SessionLogPane* findPane(LaunchTask* proc) const;
    DetachedLogWindow* findDetachedWindow(LaunchTask* proc) const;
    void focusPane(SessionLogPane* pane);
    void focusSessionByShortcut(int slotIndex);
    void detachPane(SessionLogPane* pane, const QPoint& globalPos = QPoint());
    void reattachPane(SessionLogPane* pane);
    void insertDockedPaneSorted(SessionLogPane* pane);
    void rebuildSplitGrid();
    void saveSingleSessionLog(LaunchTask* proc);
    LogView* activeLogView() const;
    void updateSessionBarVisibility();
    void updateViewModeUi();

   private:
    Ui::LogPage* ui;
    BaseInstance* m_instance;
    LaunchTask* m_process = nullptr;

    QTabBar* m_sessionTabs = nullptr;
    QPushButton* m_tileWindowsBtn = nullptr;
    QPushButton* m_viewModeBtn = nullptr;
    QPushButton* m_killSessionBtn = nullptr;
    QStackedWidget* m_logStack = nullptr;
    QWidget* m_splitContainer = nullptr;
    QSplitter* m_rootSplit = nullptr;
    QList<QSplitter*> m_rowSplits;
    QList<SessionLogPane*> m_panes;
    QHash<LaunchTask*, QPointer<DetachedLogWindow>> m_detachedWindows;
    QTimer* m_metricsTimer = nullptr;
    bool m_userToggledViewMode = false;

    LogFormatProxyModel* m_proxy;
    QFont m_logFont;
    shared_qobject_ptr<LogModel> m_model;
};
