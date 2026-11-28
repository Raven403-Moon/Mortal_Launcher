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

#include "LogPage.h"
#include "ui_LogPage.h"

#include "Application.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

#include "FileSystem.h"
#include "launch/LaunchTask.h"
#include "settings/Setting.h"

#include "ui/GuiUtil.h"
#include "ui/WindowTiler.h"
#include "ui/themes/ThemeManager.h"

#include <BuildConfig.h>

void LogFormatProxyModel::setFilterText(const QString& text)
{
    if (m_filterText == text) {
        return;
    }
    beginFilterChange();
    m_filterText = text;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

bool LogFormatProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    if (m_filterText.isEmpty()) {
        return true;
    }
    if (!sourceModel()) {
        return false;
    }
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    return idx.data(Qt::DisplayRole).toString().contains(m_filterText, Qt::CaseInsensitive);
}

QVariant LogFormatProxyModel::data(const QModelIndex& index, int role) const
{
    const LogColors& colors = APPLICATION_DYN && APPLICATION_DYN->themeManager()
                                  ? APPLICATION_DYN->themeManager()->getLogColors()
                                  : LogColors{};

    switch (role) {
        case Qt::FontRole:
            return m_font;
        case Qt::ForegroundRole: {
            MessageLevel level = static_cast<MessageLevel::Enum>(QSortFilterProxyModel::data(index, LogModel::LevelRole).toInt());
            QColor result = colors.foreground.value(level);

            if (result.isValid())
                return result;

            break;
        }
        case Qt::BackgroundRole: {
            MessageLevel level = static_cast<MessageLevel::Enum>(QSortFilterProxyModel::data(index, LogModel::LevelRole).toInt());
            QColor result = colors.background.value(level);

            if (result.isValid())
                return result;

            break;
        }
    }

    return QSortFilterProxyModel::data(index, role);
}

QModelIndex LogFormatProxyModel::find(const QModelIndex& start, const QString& value, bool reverse) const
{
    QModelIndex parentIndex = parent(start);
    auto compare = [this, start, parentIndex, value](int r) -> QModelIndex {
        QModelIndex idx = index(r, start.column(), parentIndex);
        if (!idx.isValid() || idx == start) {
            return QModelIndex();
        }
        QVariant v = data(idx, Qt::DisplayRole);
        QString t = v.toString();
        if (t.contains(value, Qt::CaseInsensitive))
            return idx;
        return QModelIndex();
    };
    if (reverse) {
        int from = start.row();
        int to = 0;

        for (int i = 0; i < 2; ++i) {
            for (int r = from; (r >= to); --r) {
                auto idx = compare(r);
                if (idx.isValid())
                    return idx;
            }
            from = rowCount() - 1;
            to = start.row();
        }
    } else {
        int from = start.row();
        int to = rowCount(parentIndex);

        for (int i = 0; i < 2; ++i) {
            for (int r = from; (r < to); ++r) {
                auto idx = compare(r);
                if (idx.isValid())
                    return idx;
            }
            from = 0;
            to = start.row();
        }
    }
    return QModelIndex();
}

QString SessionLogPane::formatDuration(qint64 totalSeconds)
{
    const qint64 safeSecs = qMax<qint64>(0, totalSeconds);
    const qint64 hours = safeSecs / 3600;
    const qint64 mins = (safeSecs % 3600) / 60;
    const qint64 secs = safeSecs % 60;
    if (hours > 0) {
        return QString("%1:%2:%3").arg(hours).arg(mins, 2, 10, QLatin1Char('0')).arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QString("%1:%2").arg(mins, 2, 10, QLatin1Char('0')).arg(secs, 2, 10, QLatin1Char('0'));
}

SessionLogPane::SessionLogPane(LaunchTask* task, const QFont& font, QWidget* parent)
    : QFrame(parent), m_task(task)
{
    setObjectName(QStringLiteral("sessionLogPane"));
    setFrameShape(QFrame::StyledPanel);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(0);

    m_headerBar = new QFrame(this);
    m_headerBar->setObjectName(QStringLiteral("sessionPaneHeader"));
    m_headerBar->setFixedHeight(26);
    m_headerBar->setToolTip(tr("Drag pane header away or click Popout to tear off into a separate window"));
    m_headerBar->installEventFilter(this);

    auto* headerLayout = new QHBoxLayout(m_headerBar);
    headerLayout->setContentsMargins(5, 2, 4, 2);
    headerLayout->setSpacing(2);

    m_titleLabel = new QLabel(m_headerBar);
    m_titleLabel->setMinimumWidth(68);
    m_titleLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    m_metricsLabel = new QLabel(m_headerBar);
    m_metricsLabel->setObjectName(QStringLiteral("sessionMetricsLabel"));
    m_metricsLabel->setStyleSheet(QStringLiteral("color: #7dd3fc; font-size: 10px; padding: 0 2px;"));

    m_statusLabel = new QLabel(m_headerBar);

    auto makeMiniBtn = [this](const QString& text, const QString& tip) {
        auto* btn = new QToolButton(m_headerBar);
        btn->setText(text);
        btn->setToolTip(tip);
        btn->setAutoRaise(true);
        btn->setFixedHeight(19);
        btn->setStyleSheet(QStringLiteral(
            "QToolButton { color: #cbd5e1; border: 1px solid #334155; border-radius: 3px; padding: 0 3px; font-size: 10px; }"
            "QToolButton:hover { background: #1e293b; border-color: #38bdf8; color: #f8fafc; }"
            "QToolButton:disabled { color: #64748b; border-color: #1e293b; }"));
        return btn;
    };

    m_gameBtn = makeMiniBtn(tr("Game"), tr("Bring this session game window to foreground (Ctrl+1..Ctrl+8)"));
    m_detachBtn = makeMiniBtn(tr("Popout"), tr("Detach into standalone window (or drag header)"));
    m_saveBtn = makeMiniBtn(tr("Save"), tr("Save this session log (logN.log)"));
    m_focusBtn = makeMiniBtn(tr("Zoom"), tr("Focus this session in tab view"));
    m_killBtn = makeMiniBtn(tr("Kill"), tr("Terminate this session"));
    m_closeBtn = makeMiniBtn(QStringLiteral("X"), tr("Remove finished session from view"));

    headerLayout->addWidget(m_titleLabel, 1);
    headerLayout->addWidget(m_metricsLabel, 0);
    headerLayout->addWidget(m_statusLabel, 0);
    headerLayout->addWidget(m_gameBtn, 0);
    headerLayout->addWidget(m_detachBtn, 0);
    headerLayout->addWidget(m_saveBtn, 0);
    headerLayout->addWidget(m_focusBtn, 0);
    headerLayout->addWidget(m_killBtn, 0);
    headerLayout->addWidget(m_closeBtn, 0);

    m_logView = new LogView(this);
    m_logView->setReadOnly(true);
    m_logView->setUndoRedoEnabled(false);
    m_logView->setCenterOnScroll(false);
    m_logView->setTextInteractionFlags(Qt::LinksAccessibleByKeyboard | Qt::LinksAccessibleByMouse | Qt::TextBrowserInteraction |
                                       Qt::TextSelectableByKeyboard | Qt::TextSelectableByMouse);
    m_logView->installEventFilter(this);
    if (m_logView->viewport()) {
        m_logView->viewport()->installEventFilter(this);
    }

    m_proxy = new LogFormatProxyModel(this);
    m_proxy->setFont(font);
    if (m_task) {
        m_model = m_task->getLogModel();
        m_proxy->setSourceModel(m_model.get());
        m_logView->setModel(m_proxy);
        m_logView->setWordWrap(m_model->wrapLines());
        m_logView->setColorLines(m_model->colorLines());
        connect(m_task.data(), &LaunchTask::sessionStateChanged, this, &SessionLogPane::updateState);
    }

    connect(m_gameBtn, &QToolButton::clicked, this, [this] {
        if (m_task) {
            emit focusGameRequested(m_task.data());
        }
    });
    connect(m_detachBtn, &QToolButton::clicked, this, [this] {
        if (m_detached) {
            emit dockRequested(this);
        } else {
            emit detachRequested(this, QCursor::pos());
        }
    });
    connect(m_focusBtn, &QToolButton::clicked, this, [this] {
        if (m_task) {
            emit focusRequested(this);
            emit expandRequested(m_task.data());
        }
    });
    connect(m_saveBtn, &QToolButton::clicked, this, [this] {
        if (m_task) {
            emit saveRequested(m_task.data());
        }
    });
    connect(m_killBtn, &QToolButton::clicked, this, [this] {
        if (m_task) {
            emit killRequested(m_task.data());
        }
    });
    connect(m_closeBtn, &QToolButton::clicked, this, [this] {
        if (m_task) {
            emit closeRequested(m_task.data());
        }
    });

    layout->addWidget(m_headerBar);
    layout->addWidget(m_logView, 1);

    updateState();
    refreshMetrics();
    updateStyle();
}

void SessionLogPane::setFont(const QFont& font)
{
    if (m_proxy) {
        m_proxy->setFont(font);
    }
}

void SessionLogPane::setFocused(bool focused)
{
    if (m_focused == focused) {
        return;
    }
    m_focused = focused;
    updateStyle();
}

void SessionLogPane::setDetached(bool detached)
{
    if (m_detached == detached) {
        return;
    }
    m_detached = detached;
    if (detached) {
        m_detachBtn->setText(tr("Dock"));
        m_detachBtn->setToolTip(tr("Merge this log pane back into the main HUD window"));
        m_focusBtn->hide();
        m_closeBtn->hide();
    } else {
        m_detachBtn->setText(tr("Popout"));
        m_detachBtn->setToolTip(tr("Detach into standalone window (or drag header)"));
        m_focusBtn->show();
        updateState();
    }
}

void SessionLogPane::setFilterText(const QString& text)
{
    if (m_proxy) {
        m_proxy->setFilterText(text);
    }
}

void SessionLogPane::updateState()
{
    if (!m_task) {
        m_titleLabel->setText(tr("Closed"));
        m_statusLabel->clear();
        m_gameBtn->setEnabled(false);
        m_killBtn->setEnabled(false);
        m_closeBtn->setVisible(!m_detached);
        refreshMetrics();
        return;
    }

    const int idx = qMax(1, m_task->sessionIndex());
    const QString accountName = m_task->accountDisplayName();
    m_titleLabel->setText(accountName.isEmpty() ? QString("log%1").arg(idx) : QString("log%1: %2").arg(idx).arg(accountName));
    m_titleLabel->setToolTip(QString("log%1.log - %2\n%3").arg(idx).arg(m_task->sessionLabel(), m_task->effectiveGameRoot()));

    if (m_task->isSessionActive()) {
        m_statusLabel->setText(tr("RUN"));
        m_statusLabel->setStyleSheet(QStringLiteral("color: #22d3ee; font-weight: bold; font-size: 10px; padding: 0 3px;"));
        m_gameBtn->setEnabled(m_task->pid() > 0);
        m_killBtn->setEnabled(true);
        m_killBtn->show();
        m_closeBtn->hide();
    } else if (m_task->wasSuccessful()) {
        m_statusLabel->setText(tr("OK"));
        m_statusLabel->setStyleSheet(QStringLiteral("color: #4ade80; font-weight: bold; font-size: 10px; padding: 0 3px;"));
        m_gameBtn->setEnabled(false);
        m_killBtn->setEnabled(false);
        m_killBtn->hide();
        m_closeBtn->setVisible(!m_detached);
    } else {
        m_statusLabel->setText(tr("END"));
        m_statusLabel->setStyleSheet(QStringLiteral("color: #f87171; font-weight: bold; font-size: 10px; padding: 0 3px;"));
        m_gameBtn->setEnabled(false);
        m_killBtn->setEnabled(false);
        m_killBtn->hide();
        m_closeBtn->setVisible(!m_detached);
    }
    refreshMetrics();
}

void SessionLogPane::refreshMetrics()
{
    if (!m_metricsLabel || !m_task) {
        if (m_metricsLabel) {
            m_metricsLabel->clear();
        }
        return;
    }

    const QString duration = formatDuration(m_task->elapsedSeconds());
    const qint64 pid = m_task->pid();
    m_gameBtn->setEnabled(m_task->isSessionActive() && pid > 0);

    if (m_task->isSessionActive() && pid > 0) {
        const qint64 memBytes = WindowTiler::queryProcessMemoryBytes(pid);
        if (memBytes >= 0) {
            const qint64 memMiB = memBytes / (1024 * 1024);
            m_metricsLabel->setText(QString("%1MB %2").arg(memMiB).arg(duration));
            return;
        }
    }
    m_metricsLabel->setText(duration);
}

bool SessionLogPane::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_headerBar) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* mouseEv = static_cast<QMouseEvent*>(event);
            emit focusRequested(this);
            if (!m_detached && mouseEv->button() == Qt::LeftButton) {
                m_draggingHeader = true;
                m_dragStartGlobal = mouseEv->globalPosition().toPoint();
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingHeader) {
            auto* mouseEv = static_cast<QMouseEvent*>(event);
            if (!m_detached && (mouseEv->buttons() & Qt::LeftButton)) {
                const QPoint curPos = mouseEv->globalPosition().toPoint();
                if ((curPos - m_dragStartGlobal).manhattanLength() > 48) {
                    m_draggingHeader = false;
                    emit detachRequested(this, curPos);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_draggingHeader = false;
        }
    } else if ((watched == m_logView || (m_logView && watched == m_logView->viewport())) &&
               (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn)) {
        emit focusRequested(this);
    }
    return QFrame::eventFilter(watched, event);
}

void SessionLogPane::updateStyle()
{
    if (m_focused) {
        setStyleSheet(QStringLiteral("#sessionLogPane { border: 2px solid #22d3ee; background: #080f1d; border-radius: 4px; }"));
        m_headerBar->setStyleSheet(
            QStringLiteral("#sessionPaneHeader { background: #10243e; border-bottom: 1px solid #0ea5e9; }"));
        m_titleLabel->setStyleSheet(QStringLiteral("color: #e0f2fe; font-weight: bold; font-size: 11px;"));
    } else {
        setStyleSheet(QStringLiteral("#sessionLogPane { border: 1px solid #1e3554; background: #080f1d; border-radius: 4px; }"));
        m_headerBar->setStyleSheet(
            QStringLiteral("#sessionPaneHeader { background: #0c1729; border-bottom: 1px solid #1e293b; }"));
        m_titleLabel->setStyleSheet(QStringLiteral("color: #94a3b8; font-weight: bold; font-size: 11px;"));
    }
}

DetachedLogWindow::DetachedLogWindow(SessionLogPane* pane, const QString& instanceName, QWidget* parent)
    : QMainWindow(parent), m_pane(pane)
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    const QString label = (pane && pane->task()) ? pane->task()->sessionLabel() : tr("Session Log");
    setWindowTitle(QString("%1 - %2 [Detached]").arg(label, instanceName));
    resize(720, 480);

    auto* toolbar = new QToolBar(this);
    toolbar->setMovable(false);
    toolbar->setFloatable(false);

    auto* titleLabel = new QLabel(tr("Detached Session: %1").arg(label), toolbar);
    titleLabel->setContentsMargins(6, 0, 12, 0);
    toolbar->addWidget(titleLabel);

    auto* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);

    m_dockBtn = new QPushButton(tr("Dock / Merge to HUD"), toolbar);
    m_dockBtn->setObjectName(QStringLiteral("dockToHudBtn"));
    toolbar->addWidget(m_dockBtn);
    addToolBar(Qt::TopToolBarArea, toolbar);

    if (m_pane) {
        m_pane->setDetached(true);
        setCentralWidget(m_pane);
        m_pane->show();
    }

    connect(m_dockBtn, &QPushButton::clicked, this, [this] { emit dockRequested(m_pane); });
}

void DetachedLogWindow::prepareForDestroy()
{
    m_closingWithoutDock = true;
}

SessionLogPane* DetachedLogWindow::releasePane(QWidget* newParent)
{
    SessionLogPane* released = m_pane;
    m_pane = nullptr;
    if (released) {
        takeCentralWidget();
        released->setParent(newParent);
        released->setDetached(false);
    }
    return released;
}

void DetachedLogWindow::closeEvent(QCloseEvent* event)
{
    if (!m_closingWithoutDock && m_pane) {
        event->ignore();
        emit dockRequested(m_pane);
        return;
    }
    QMainWindow::closeEvent(event);
}

LogPage::GridDimensions LogPage::computeSplitGrid(int paneCount)
{
    if (paneCount <= 1) {
        return { 1, 1 };
    }
    if (paneCount == 2) {
        return { 1, 2 };
    }
    if (paneCount <= 4) {
        return { 2, 2 };
    }
    if (paneCount <= 6) {
        return { 2, 3 };
    }
    if (paneCount <= 8) {
        return { 2, 4 };
    }
    const int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(paneCount))));
    const int rows = static_cast<int>(std::ceil(static_cast<double>(paneCount) / cols));
    return { rows, cols };
}

LogPage::LogPage(BaseInstance* instance, QWidget* parent) : QWidget(parent), ui(new Ui::LogPage), m_instance(instance)
{
    ui->setupUi(this);

    m_proxy = new LogFormatProxyModel(this);

    // set up fonts in the log proxy
    {
        QString fontFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
        int fontSize = 10;
        if (APPLICATION_DYN && APPLICATION_DYN->settings()) {
            fontFamily = APPLICATION_DYN->settings()->get("ConsoleFont").toString();
            bool conversionOk = false;
            fontSize = APPLICATION_DYN->settings()->get("ConsoleFontSize").toInt(&conversionOk);
            if (!conversionOk) {
                fontSize = 11;
            }
        }
        m_logFont = QFont(fontFamily, fontSize);
        m_proxy->setFont(m_logFont);
    }

    ui->text->setModel(m_proxy);

    // replace the single text cell with a stack holding single tab view + N-pane split HUD
    {
        m_logStack = new QStackedWidget(this);
        ui->gridLayout->removeWidget(ui->text);
        m_logStack->addWidget(ui->text);  // index 0: focused/tab view

        m_splitContainer = new QWidget(m_logStack);
        auto* splitLayout = new QVBoxLayout(m_splitContainer);
        splitLayout->setContentsMargins(0, 0, 0, 0);
        splitLayout->setSpacing(0);
        m_rootSplit = new QSplitter(Qt::Vertical, m_splitContainer);
        m_rootSplit->setObjectName(QStringLiteral("splitHudRoot"));
        m_rootSplit->setChildrenCollapsible(false);
        splitLayout->addWidget(m_rootSplit);
        m_logStack->addWidget(m_splitContainer);  // index 1: split HUD view

        ui->gridLayout->addWidget(m_logStack, 2, 0, 1, 5);
    }

    // set up session tabs, window tiler button, split HUD toggle, and per-session kill button
    {
        m_sessionTabs = new QTabBar(ui->sessionBar);
        m_sessionTabs->setExpanding(false);
        m_sessionTabs->setDrawBase(false);
        m_sessionTabs->setTabsClosable(true);

        m_tileWindowsBtn = new QPushButton(tr("Tile"), ui->sessionBar);
        m_tileWindowsBtn->setObjectName(QStringLiteral("tileWindowsBtn"));
        m_tileWindowsBtn->setToolTip(tr("Arrange active game windows cleanly in a grid across the screen"));

        m_viewModeBtn = new QPushButton(tr("Split HUD"), ui->sessionBar);
        m_viewModeBtn->setObjectName(QStringLiteral("splitViewBtn"));
        m_viewModeBtn->setCheckable(true);
        m_viewModeBtn->setChecked(false);
        m_viewModeBtn->setToolTip(tr("Show all open session logs side by side in a terminal split grid"));

        m_killSessionBtn = new QPushButton(tr("Kill Session"), ui->sessionBar);
        m_killSessionBtn->setEnabled(false);

        ui->sessionBarLayout->addWidget(m_sessionTabs, 1);
        ui->sessionBarLayout->addWidget(m_tileWindowsBtn, 0);
        ui->sessionBarLayout->addWidget(m_viewModeBtn, 0);
        ui->sessionBarLayout->addWidget(m_killSessionBtn, 0);

        connect(m_sessionTabs, &QTabBar::currentChanged, this, &LogPage::onSessionTabChanged);
        connect(m_sessionTabs, &QTabBar::tabCloseRequested, this, &LogPage::onSessionTabCloseRequested);
        connect(m_tileWindowsBtn, &QPushButton::clicked, this, &LogPage::onTileWindowsClicked);
        connect(m_viewModeBtn, &QPushButton::clicked, this, [this](bool checked) {
            m_userToggledViewMode = true;
            setSplitViewEnabled(checked);
        });
        connect(m_killSessionBtn, &QPushButton::clicked, this, &LogPage::onKillSessionClicked);

        if (m_instance) {
            const auto tasks = m_instance->launchTasks();
            for (LaunchTask* task : tasks) {
                addSessionTab(task, false);
            }

            auto* activeOrLatest = m_instance->getLaunchTask();
            if (activeOrLatest) {
                const int idx = findSessionTabIndex(activeOrLatest);
                if (idx >= 0) {
                    m_sessionTabs->setCurrentIndex(idx);
                }
                setInstanceLaunchTaskChanged(activeOrLatest, true);
            }

            connect(m_instance, &BaseInstance::launchTaskAdded, this, &LogPage::onLaunchTaskAdded);
            connect(m_instance, &BaseInstance::launchTaskRemoved, this, &LogPage::onLaunchTaskRemoved);
            connect(m_instance, &BaseInstance::launchTaskChanged, this, &LogPage::onInstanceLaunchTaskChanged);
        }

        if (m_panes.size() >= 2) {
            setSplitViewEnabled(true);
        } else {
            updateViewModeUi();
        }
        updateSessionBarVisibility();
    }

    connect(ui->filterBar, &QLineEdit::textChanged, this, &LogPage::applyKeywordFilter);
    connect(ui->filterAllCheckbox, &QCheckBox::toggled, this, &LogPage::applyKeywordFilter);

    m_metricsTimer = new QTimer(this);
    m_metricsTimer->setInterval(1000);
    connect(m_metricsTimer, &QTimer::timeout, this, &LogPage::refreshPaneMetrics);
    m_metricsTimer->start();

    for (int i = 1; i <= 8; ++i) {
        auto* shortcut = new QShortcut(QKeySequence(QString("Ctrl+%1").arg(i)), this);
        connect(shortcut, &QShortcut::activated, this, [this, i] { focusSessionByShortcut(i); });
    }

    auto findShortcut = new QShortcut(QKeySequence(QKeySequence::Find), this);
    connect(findShortcut, &QShortcut::activated, this, &LogPage::findActivated);
    auto findNextShortcut = new QShortcut(QKeySequence(QKeySequence::FindNext), this);
    connect(findNextShortcut, &QShortcut::activated, this, &LogPage::findNextActivated);
    connect(ui->searchBar, &QLineEdit::returnPressed, this, &LogPage::on_findButton_clicked);
    auto findPreviousShortcut = new QShortcut(QKeySequence(QKeySequence::FindPrevious), this);
    connect(findPreviousShortcut, &QShortcut::activated, this, &LogPage::findPreviousActivated);
}

LogPage::~LogPage()
{
    if (m_metricsTimer) {
        m_metricsTimer->stop();
    }
    const auto windows = m_detachedWindows.values();
    m_detachedWindows.clear();
    for (const QPointer<DetachedLogWindow>& winPtr : windows) {
        if (DetachedLogWindow* win = winPtr.data()) {
            win->prepareForDestroy();
            win->close();
            delete win;
        }
    }
    delete ui;
}

QList<SessionLogPane*> LogPage::allPanes() const
{
    QList<SessionLogPane*> result = m_panes;
    for (auto it = m_detachedWindows.cbegin(); it != m_detachedWindows.cend(); ++it) {
        if (it.value() && it.value()->pane() && !result.contains(it.value()->pane())) {
            result.append(it.value()->pane());
        }
    }
    return result;
}

bool LogPage::isSplitViewActive() const
{
    return m_logStack && m_logStack->currentIndex() == 1;
}

void LogPage::setSplitViewEnabled(bool enabled)
{
    const bool useSplit = enabled && !m_panes.isEmpty();
    if (m_logStack) {
        m_logStack->setCurrentIndex(useSplit ? 1 : 0);
    }
    if (m_viewModeBtn) {
        m_viewModeBtn->setChecked(useSplit);
    }
    updateViewModeUi();
}

void LogPage::updateViewModeUi()
{
    if (m_viewModeBtn) {
        m_viewModeBtn->setText(isSplitViewActive() ? tr("Tab View") : tr("Split HUD (%1)").arg(m_panes.size()));
        m_viewModeBtn->setEnabled(!m_panes.isEmpty());
    }
    if (m_tileWindowsBtn) {
        const bool hasAnyActivePid = m_instance && !m_instance->activeLaunchTasks().isEmpty();
        m_tileWindowsBtn->setEnabled(hasAnyActivePid);
    }
}

void LogPage::modelStateToUI()
{
    if (!m_model) {
        return;
    }
    if (m_model->wrapLines()) {
        ui->text->setWordWrap(true);
        ui->wrapCheckbox->setCheckState(Qt::Checked);
    } else {
        ui->text->setWordWrap(false);
        ui->wrapCheckbox->setCheckState(Qt::Unchecked);
    }
    if (m_model->colorLines()) {
        ui->text->setColorLines(true);
        ui->colorCheckbox->setCheckState(Qt::Checked);
    } else {
        ui->text->setColorLines(false);
        ui->colorCheckbox->setCheckState(Qt::Unchecked);
    }
    if (m_model->suspended()) {
        ui->trackLogCheckbox->setCheckState(Qt::Unchecked);
    } else {
        ui->trackLogCheckbox->setCheckState(Qt::Checked);
    }
}

void LogPage::UIToModelState()
{
    if (!m_model) {
        return;
    }
    m_model->setLineWrap(ui->wrapCheckbox->checkState() == Qt::Checked);
    m_model->setColorLines(ui->colorCheckbox->checkState() == Qt::Checked);
    m_model->suspend(ui->trackLogCheckbox->checkState() != Qt::Checked);
}

void LogPage::setInstanceLaunchTaskChanged(LaunchTask* proc, bool initial)
{
    m_process = proc;
    if (m_process) {
        m_model = proc->getLogModel();
        m_proxy->setSourceModel(m_model.get());
        if (initial) {
            modelStateToUI();
        } else {
            UIToModelState();
        }
    } else {
        m_proxy->setSourceModel(nullptr);
        m_model.reset();
    }
    if (m_killSessionBtn) {
        m_killSessionBtn->setEnabled(m_process && m_process->isSessionActive());
    }
    for (SessionLogPane* pane : allPanes()) {
        if (pane) {
            pane->setFocused(pane->task() == proc);
        }
    }
    applyKeywordFilter();
}

void LogPage::onInstanceLaunchTaskChanged(LaunchTask* proc)
{
    if (!proc) {
        setInstanceLaunchTaskChanged(nullptr, false);
        return;
    }
    const int idx = findSessionTabIndex(proc);
    if (idx >= 0 && m_sessionTabs->currentIndex() != idx) {
        m_sessionTabs->setCurrentIndex(idx);
    } else {
        setInstanceLaunchTaskChanged(proc, false);
    }
}

void LogPage::onLaunchTaskAdded(LaunchTask* proc)
{
    addSessionTab(proc, true);
    if (m_panes.size() >= 2 && !m_userToggledViewMode) {
        setSplitViewEnabled(true);
    } else {
        updateViewModeUi();
    }
    updateSessionBarVisibility();
}

void LogPage::onLaunchTaskRemoved(LaunchTask* proc)
{
    const int idx = findSessionTabIndex(proc);
    if (idx >= 0) {
        m_sessionTabs->removeTab(idx);
    }
    if (DetachedLogWindow* detachedWin = m_detachedWindows.take(proc).data()) {
        detachedWin->prepareForDestroy();
        detachedWin->close();
        delete detachedWin;
    }
    if (auto* pane = findDockedPane(proc)) {
        m_panes.removeOne(pane);
        pane->setParent(nullptr);
        delete pane;
        rebuildSplitGrid();
    }
    if (m_panes.size() <= 1 && !m_userToggledViewMode) {
        setSplitViewEnabled(false);
    } else {
        updateViewModeUi();
    }
    if (m_process == proc) {
        if (m_sessionTabs->currentIndex() >= 0) {
            onSessionTabChanged(m_sessionTabs->currentIndex());
        } else {
            setInstanceLaunchTaskChanged(nullptr, false);
        }
    }
    updateSessionBarVisibility();
}

void LogPage::onSessionTabChanged(int index)
{
    if (index < 0 || index >= m_sessionTabs->count()) {
        setInstanceLaunchTaskChanged(nullptr, false);
        return;
    }
    auto* task = static_cast<LaunchTask*>(m_sessionTabs->tabData(index).value<void*>());
    setInstanceLaunchTaskChanged(task, false);
}

void LogPage::onSessionTabCloseRequested(int index)
{
    if (index < 0 || index >= m_sessionTabs->count()) {
        return;
    }
    auto* task = static_cast<LaunchTask*>(m_sessionTabs->tabData(index).value<void*>());
    if (task && !task->isSessionActive() && m_instance) {
        m_instance->removeFinishedLaunchTask(task);
    }
}

void LogPage::onKillSessionClicked()
{
    if (m_process && m_process->isSessionActive() && APPLICATION_DYN) {
        APPLICATION_DYN->killSession(m_instance, m_process);
    }
}

void LogPage::onTileWindowsClicked()
{
    if (APPLICATION_DYN && m_instance) {
        APPLICATION_DYN->tileInstanceWindows(m_instance);
    } else if (m_instance) {
        QList<qint64> pids;
        for (LaunchTask* task : m_instance->activeLaunchTasks()) {
            if (task && task->pid() > 0) {
                pids.append(task->pid());
            }
        }
        WindowTiler::tileWindowsForPids(pids);
    }
}

void LogPage::applyKeywordFilter()
{
    const QString filterText = ui->filterBar ? ui->filterBar->text() : QString();
    const bool filterAll = ui->filterAllCheckbox && ui->filterAllCheckbox->isChecked();

    if (m_proxy) {
        m_proxy->setFilterText(filterText);
    }
    for (SessionLogPane* pane : allPanes()) {
        if (!pane) {
            continue;
        }
        const bool applyHere = filterAll || (pane->task() && pane->task() == m_process);
        pane->setFilterText(applyHere ? filterText : QString());
    }
}

void LogPage::refreshPaneMetrics()
{
    for (SessionLogPane* pane : allPanes()) {
        if (pane) {
            pane->refreshMetrics();
        }
    }
}

void LogPage::insertDockedPaneSorted(SessionLogPane* pane)
{
    if (!pane || m_panes.contains(pane)) {
        return;
    }
    m_panes.append(pane);
    std::stable_sort(m_panes.begin(), m_panes.end(), [](const SessionLogPane* a, const SessionLogPane* b) {
        const int idxA = (a && a->task()) ? a->task()->sessionIndex() : 0;
        const int idxB = (b && b->task()) ? b->task()->sessionIndex() : 0;
        return idxA < idxB;
    });
}

void LogPage::addSessionTab(LaunchTask* proc, bool selectTab)
{
    if (!proc || findSessionTabIndex(proc) >= 0) {
        return;
    }
    const int idx = m_sessionTabs->addTab(proc->sessionLabel());
    m_sessionTabs->setTabData(idx, QVariant::fromValue<void*>(proc));
    updateSessionTab(idx);

    if (!findPane(proc)) {
        auto* pane = new SessionLogPane(proc, m_logFont, m_splitContainer);
        connect(pane, &SessionLogPane::focusRequested, this, &LogPage::focusPane);
        connect(pane, &SessionLogPane::expandRequested, this, [this](LaunchTask* targetTask) {
            m_userToggledViewMode = true;
            setSplitViewEnabled(false);
            const int tabIdx = findSessionTabIndex(targetTask);
            if (tabIdx >= 0) {
                m_sessionTabs->setCurrentIndex(tabIdx);
            }
        });
        connect(pane, &SessionLogPane::focusGameRequested, this, [](LaunchTask* targetTask) {
            if (targetTask && targetTask->pid() > 0) {
                WindowTiler::focusWindowForPid(targetTask->pid());
            }
        });
        connect(pane, &SessionLogPane::detachRequested, this, &LogPage::detachPane);
        connect(pane, &SessionLogPane::dockRequested, this, &LogPage::reattachPane);
        connect(pane, &SessionLogPane::saveRequested, this, &LogPage::saveSingleSessionLog);
        connect(pane, &SessionLogPane::killRequested, this, [this](LaunchTask* targetTask) {
            if (targetTask && targetTask->isSessionActive() && APPLICATION_DYN) {
                APPLICATION_DYN->killSession(m_instance, targetTask);
            }
        });
        connect(pane, &SessionLogPane::closeRequested, this, [this](LaunchTask* targetTask) {
            if (targetTask && !targetTask->isSessionActive() && m_instance) {
                m_instance->removeFinishedLaunchTask(targetTask);
            }
        });

        insertDockedPaneSorted(pane);
        applyKeywordFilter();
        rebuildSplitGrid();
    }

    connect(proc, &LaunchTask::sessionStateChanged, this, [this, proc] {
        const int tabIdx = findSessionTabIndex(proc);
        if (tabIdx >= 0) {
            updateSessionTab(tabIdx);
        }
        if (auto* pane = findPane(proc)) {
            pane->updateState();
        }
        if (m_process == proc && m_killSessionBtn) {
            m_killSessionBtn->setEnabled(proc->isSessionActive());
        }
        updateViewModeUi();
    });

    if (selectTab) {
        m_sessionTabs->setCurrentIndex(idx);
    }
}

void LogPage::detachPane(SessionLogPane* pane, const QPoint& globalPos)
{
    if (!pane) {
        return;
    }
    LaunchTask* task = pane->task();
    if (pane->isDetached()) {
        if (DetachedLogWindow* existing = findDetachedWindow(task)) {
            existing->raise();
            existing->activateWindow();
        }
        return;
    }

    m_panes.removeOne(pane);
    pane->setParent(nullptr);
    rebuildSplitGrid();

    const QString instName = m_instance ? m_instance->name() : tr("Instance");
    auto* win = new DetachedLogWindow(pane, instName, nullptr);
    connect(win, &DetachedLogWindow::dockRequested, this, &LogPage::reattachPane);
    m_detachedWindows.insert(task, win);

    if (!globalPos.isNull()) {
        win->move(globalPos.x() - 140, qMax(0, globalPos.y() - 24));
    } else {
        const int cascadeOffset = (m_detachedWindows.size() - 1) * 32;
        win->move(120 + cascadeOffset, 100 + cascadeOffset);
    }
    win->show();
    win->raise();

    if (m_panes.isEmpty() && isSplitViewActive()) {
        setSplitViewEnabled(false);
    } else {
        updateViewModeUi();
    }
}

void LogPage::reattachPane(SessionLogPane* pane)
{
    if (!pane) {
        return;
    }
    LaunchTask* keyToRemove = nullptr;
    DetachedLogWindow* win = nullptr;
    for (auto it = m_detachedWindows.begin(); it != m_detachedWindows.end(); ++it) {
        if (it.value() && it.value()->pane() == pane) {
            keyToRemove = it.key();
            win = it.value().data();
            break;
        }
    }
    if (!win) {
        return;
    }

    m_detachedWindows.remove(keyToRemove);
    disconnect(win, nullptr, this, nullptr);
    win->releasePane(m_splitContainer);
    win->prepareForDestroy();
    win->close();
    win->deleteLater();

    insertDockedPaneSorted(pane);
    applyKeywordFilter();
    rebuildSplitGrid();

    if (m_panes.size() >= 2 && !m_userToggledViewMode) {
        setSplitViewEnabled(true);
    } else {
        updateViewModeUi();
    }
    focusPane(pane);
}

bool LogPage::detachSession(LaunchTask* proc)
{
    if (!proc) {
        return false;
    }
    if (isSessionDetached(proc)) {
        if (DetachedLogWindow* win = findDetachedWindow(proc)) {
            win->raise();
            win->activateWindow();
        }
        return true;
    }
    SessionLogPane* pane = findDockedPane(proc);
    if (!pane) {
        return false;
    }
    detachPane(pane);
    return isSessionDetached(proc);
}

bool LogPage::reattachSession(LaunchTask* proc)
{
    if (!proc) {
        return false;
    }
    DetachedLogWindow* win = findDetachedWindow(proc);
    if (!win || !win->pane()) {
        return false;
    }
    reattachPane(win->pane());
    return !isSessionDetached(proc);
}

bool LogPage::isSessionDetached(LaunchTask* proc) const
{
    return findDetachedWindow(proc) != nullptr;
}

void LogPage::focusSessionByShortcut(int slotIndex)
{
    if (slotIndex <= 0) {
        return;
    }
    SessionLogPane* targetPane = nullptr;
    const QList<SessionLogPane*> candidates = allPanes();
    for (SessionLogPane* pane : candidates) {
        if (pane && pane->task() && pane->task()->sessionIndex() == slotIndex) {
            targetPane = pane;
            break;
        }
    }
    if (!targetPane && slotIndex - 1 < candidates.size()) {
        targetPane = candidates.at(slotIndex - 1);
    }
    if (!targetPane) {
        return;
    }
    focusPane(targetPane);
    if (targetPane->task() && targetPane->task()->isSessionActive() && targetPane->task()->pid() > 0) {
        WindowTiler::focusWindowForPid(targetPane->task()->pid());
    }
}

void LogPage::updateSessionTab(int index)
{
    if (index < 0 || index >= m_sessionTabs->count()) {
        return;
    }
    auto* task = static_cast<LaunchTask*>(m_sessionTabs->tabData(index).value<void*>());
    if (!task) {
        return;
    }
    QString stateSuffix;
    if (task->isSessionActive()) {
        stateSuffix = tr("Running");
        if (QWidget* closeBtn = m_sessionTabs->tabButton(index, QTabBar::RightSide)) {
            closeBtn->hide();
        }
    } else if (task->wasSuccessful()) {
        stateSuffix = tr("Exited");
        if (QWidget* closeBtn = m_sessionTabs->tabButton(index, QTabBar::RightSide)) {
            closeBtn->show();
        }
    } else {
        stateSuffix = tr("Stopped");
        if (QWidget* closeBtn = m_sessionTabs->tabButton(index, QTabBar::RightSide)) {
            closeBtn->show();
        }
    }
    m_sessionTabs->setTabText(index, QString("%1 [%2]").arg(task->sessionLabel(), stateSuffix));
}

int LogPage::findSessionTabIndex(LaunchTask* proc) const
{
    if (!proc || !m_sessionTabs) {
        return -1;
    }
    for (int i = 0; i < m_sessionTabs->count(); ++i) {
        if (m_sessionTabs->tabData(i).value<void*>() == proc) {
            return i;
        }
    }
    return -1;
}

SessionLogPane* LogPage::findDockedPane(LaunchTask* proc) const
{
    if (!proc) {
        return nullptr;
    }
    for (SessionLogPane* pane : m_panes) {
        if (pane && pane->task() == proc) {
            return pane;
        }
    }
    return nullptr;
}

DetachedLogWindow* LogPage::findDetachedWindow(LaunchTask* proc) const
{
    if (!proc) {
        return nullptr;
    }
    return m_detachedWindows.value(proc).data();
}

SessionLogPane* LogPage::findPane(LaunchTask* proc) const
{
    if (SessionLogPane* docked = findDockedPane(proc)) {
        return docked;
    }
    if (DetachedLogWindow* win = findDetachedWindow(proc)) {
        return win->pane();
    }
    return nullptr;
}

void LogPage::focusPane(SessionLogPane* pane)
{
    if (!pane || !pane->task()) {
        return;
    }
    const int idx = findSessionTabIndex(pane->task());
    if (idx >= 0 && m_sessionTabs->currentIndex() != idx) {
        m_sessionTabs->setCurrentIndex(idx);
    } else {
        setInstanceLaunchTaskChanged(pane->task(), false);
    }
}

void LogPage::rebuildSplitGrid()
{
    if (!m_rootSplit || !m_splitContainer) {
        return;
    }

    for (SessionLogPane* pane : m_panes) {
        if (pane) {
            pane->setParent(m_splitContainer);
        }
    }
    for (QSplitter* rowSplit : m_rowSplits) {
        delete rowSplit;
    }
    m_rowSplits.clear();

    if (m_panes.isEmpty()) {
        return;
    }

    const GridDimensions grid = computeSplitGrid(m_panes.size());
    int paneCursor = 0;
    QList<int> rowSizes;
    for (int r = 0; r < grid.rows && paneCursor < m_panes.size(); ++r) {
        auto* rowSplitter = new QSplitter(Qt::Horizontal, m_rootSplit);
        rowSplitter->setChildrenCollapsible(false);
        const int remainingPanes = static_cast<int>(m_panes.size()) - paneCursor;
        const int remainingRows = grid.rows - r;
        const int colsInThisRow = (remainingPanes + remainingRows - 1) / remainingRows;

        QList<int> colSizes;
        for (int c = 0; c < colsInThisRow && paneCursor < m_panes.size(); ++c) {
            SessionLogPane* pane = m_panes.at(paneCursor++);
            rowSplitter->addWidget(pane);
            pane->show();
            colSizes.append(1000);
        }
        rowSplitter->setSizes(colSizes);
        m_rootSplit->addWidget(rowSplitter);
        m_rowSplits.append(rowSplitter);
        rowSizes.append(1000);
    }
    m_rootSplit->setSizes(rowSizes);
}

QStringList LogPage::saveAllSessionLogs(const QString& targetDir) const
{
    QStringList savedPaths;
    if (targetDir.isEmpty() || !FS::ensureFolderPathExists(targetDir)) {
        return savedPaths;
    }
    QList<SessionLogPane*> panesToSave = allPanes();
    std::stable_sort(panesToSave.begin(), panesToSave.end(), [](const SessionLogPane* a, const SessionLogPane* b) {
        const int idxA = (a && a->task()) ? a->task()->sessionIndex() : 0;
        const int idxB = (b && b->task()) ? b->task()->sessionIndex() : 0;
        return idxA < idxB;
    });
    for (int i = 0; i < panesToSave.size(); ++i) {
        SessionLogPane* pane = panesToSave.at(i);
        LaunchTask* task = pane ? pane->task() : nullptr;
        if (!task) {
            continue;
        }
        const int idx = task->sessionIndex() > 0 ? task->sessionIndex() : (i + 1);
        const QString filePath = FS::PathCombine(targetDir, QString("log%1.log").arg(idx));
        if (task->writeSessionLog(filePath)) {
            savedPaths.append(filePath);
        }
    }
    if (savedPaths.isEmpty() && m_model) {
        const QString fallbackPath = FS::PathCombine(targetDir, QStringLiteral("log1.log"));
        if (m_process && m_process->writeSessionLog(fallbackPath)) {
            savedPaths.append(fallbackPath);
        }
    }
    return savedPaths;
}

void LogPage::saveSingleSessionLog(LaunchTask* proc)
{
    if (!proc) {
        return;
    }
    const int idx = qMax(1, proc->sessionIndex());
    const QString defaultDir = m_instance ? FS::PathCombine(m_instance->instanceRoot(), "logs") : QDir::currentPath();
    FS::ensureFolderPathExists(defaultDir);
    const QString suggested = FS::PathCombine(defaultDir, QString("log%1.log").arg(idx));
    const QString target = QFileDialog::getSaveFileName(this, tr("Save Session Log"), suggested, tr("Log files (*.log *.txt);;All files (*)"));
    if (target.isEmpty()) {
        return;
    }
    if (proc->writeSessionLog(target)) {
        proc->onLogLine(tr("Saved session log to: %1").arg(target), MessageLevel::Launcher);
    } else {
        proc->onLogLine(tr("Failed to save session log to: %1").arg(target), MessageLevel::Error);
    }
}

LogView* LogPage::activeLogView() const
{
    if (isSplitViewActive() && m_process) {
        if (auto* pane = findDockedPane(m_process)) {
            return pane->logView();
        }
    }
    return ui->text;
}

void LogPage::updateSessionBarVisibility()
{
    if (ui->sessionBar && m_sessionTabs) {
        ui->sessionBar->setVisible(m_sessionTabs->count() > 0);
    }
}

bool LogPage::apply()
{
    return true;
}

bool LogPage::shouldDisplay() const
{
    return true;
}

void LogPage::on_btnPaste_clicked()
{
    if (!m_model)
        return;

    m_model->append(MessageLevel::Launcher,
                    QString("Log upload triggered at: %1").arg(QDateTime::currentDateTime().toString(Qt::RFC2822Date)));
    auto url = GuiUtil::uploadPaste(tr("Minecraft Log"), m_model->toPlainText(), this);
    if (!url.has_value()) {
        m_model->append(MessageLevel::Error, QString("Log upload canceled"));
    } else if (url->isNull()) {
        m_model->append(MessageLevel::Error, QString("Log upload failed!"));
    } else {
        m_model->append(MessageLevel::Launcher, QString("Log uploaded to: %1").arg(url.value()));
    }
}

void LogPage::on_btnCopy_clicked()
{
    if (!m_model)
        return;
    m_model->append(MessageLevel::Launcher, QString("Clipboard copy at: %1").arg(QDateTime::currentDateTime().toString(Qt::RFC2822Date)));
    GuiUtil::setClipboardText(m_model->toPlainText());
}

void LogPage::on_btnClear_clicked()
{
    if (!m_model)
        return;
    m_model->clear();
    if (m_container) {
        m_container->refreshContainer();
    }
}

void LogPage::on_btnSaveLogs_clicked()
{
    const QString defaultDir = m_instance ? FS::PathCombine(m_instance->instanceRoot(), "logs") : QDir::currentPath();
    FS::ensureFolderPathExists(defaultDir);
    const QString chosenDir = QFileDialog::getExistingDirectory(this, tr("Select Folder to Save Session Logs (log1.log, log2.log...)"),
                                                              defaultDir);
    if (chosenDir.isEmpty()) {
        return;
    }

    const QStringList saved = saveAllSessionLogs(chosenDir);
    if (m_model) {
        if (saved.isEmpty()) {
            m_model->append(MessageLevel::Warning, tr("No session logs were available to save."));
        } else {
            m_model->append(MessageLevel::Launcher,
                            tr("Saved %1 session log file(s) to %2 (%3)").arg(saved.size()).arg(chosenDir, QFileInfo(saved.first()).fileName()));
        }
    }
}

void LogPage::on_btnBottom_clicked()
{
    if (auto* view = activeLogView()) {
        view->scrollToBottom();
    }
}

void LogPage::on_trackLogCheckbox_clicked(bool checked)
{
    if (!m_model)
        return;
    m_model->suspend(!checked);
}

void LogPage::on_wrapCheckbox_clicked(bool checked)
{
    ui->text->setWordWrap(checked);
    for (SessionLogPane* pane : allPanes()) {
        if (pane && pane->logView()) {
            pane->logView()->setWordWrap(checked);
        }
        if (pane && pane->task() && pane->task()->getLogModel()) {
            pane->task()->getLogModel()->setLineWrap(checked);
        }
    }
    if (!m_model)
        return;
    m_model->setLineWrap(checked);
}

void LogPage::on_colorCheckbox_clicked(bool checked)
{
    ui->text->setColorLines(checked);
    for (SessionLogPane* pane : allPanes()) {
        if (pane && pane->logView()) {
            pane->logView()->setColorLines(checked);
        }
        if (pane && pane->task() && pane->task()->getLogModel()) {
            pane->task()->getLogModel()->setColorLines(checked);
        }
    }
    if (!m_model)
        return;
    m_model->setColorLines(checked);
}

void LogPage::on_findButton_clicked()
{
    auto modifiers = QApplication::keyboardModifiers();
    bool reverse = modifiers & Qt::ShiftModifier;
    if (auto* view = activeLogView()) {
        view->findNext(ui->searchBar->text(), reverse);
    }
}

void LogPage::findNextActivated()
{
    if (auto* view = activeLogView()) {
        view->findNext(ui->searchBar->text(), false);
    }
}

void LogPage::findPreviousActivated()
{
    if (auto* view = activeLogView()) {
        view->findNext(ui->searchBar->text(), true);
    }
}

void LogPage::findActivated()
{
    if (!ui->searchBar->hasFocus()) {
        ui->searchBar->setFocus();
        ui->searchBar->selectAll();
    }
}

void LogPage::retranslate()
{
    ui->retranslateUi(this);
    if (m_tileWindowsBtn) {
        m_tileWindowsBtn->setText(tr("Tile"));
    }
    updateViewModeUi();
    for (SessionLogPane* pane : allPanes()) {
        if (pane) {
            pane->updateState();
        }
    }
}
