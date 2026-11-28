// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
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
 *      Authors: Orochimarufan <orochimarufan.x3@gmail.com>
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
#include <QObjectPtr.h>
#include <minecraft/MinecraftInstance.h>
#include <QDateTime>
#include <QProcess>
#include "minecraft/launch/MinecraftTarget.h"
#include "net/SessionProxyManager.h"
#include <QSize>
#include <QTimer>
#include "LaunchStep.h"
#include "LogModel.h"
#include "MessageLevel.h"
#include "logs/LogParser.h"

class LaunchTask : public Task {
    Q_OBJECT
   protected:
    explicit LaunchTask(MinecraftInstance* instance);
    void init();

   public:
    enum State { NotStarted, Running, Waiting, Failed, Aborted, Finished };

   public: /* methods */
    static std::unique_ptr<LaunchTask> create(MinecraftInstance* inst);
    virtual ~LaunchTask() = default;

    void appendStep(shared_qobject_ptr<LaunchStep> step);
    void prependStep(shared_qobject_ptr<LaunchStep> step);
    void setCensorFilter(QMap<QString, QString> filter);

    MinecraftInstance* instance() { return m_instance; }

    void setSessionMetadata(const QString& sessionId,
                            int sessionIndex,
                            const QString& accountDisplayName,
                            bool isOverlaySession,
                            const QString& effectiveGameRoot,
                            const QString& effectiveNativePath);

    QString sessionId() const { return m_sessionId; }
    int sessionIndex() const { return m_sessionIndex; }
    QString accountDisplayName() const { return m_accountDisplayName; }
    QString sessionLabel() const;
    bool isOverlaySession() const { return m_isOverlaySession; }
    bool isSessionActive() const { return m_sessionActive; }
    QString effectiveGameRoot() const;
    QString effectiveBinRoot() const;
    QString effectiveNativePath() const;
    QString effectiveResourcesDir() const;
    QProcessEnvironment effectiveEnvironment() const;
    QProcessEnvironment effectiveLaunchEnvironment() const;

    void setOverrideWindowSize(const QSize& size) { m_overrideWindowSize = size; }
    QSize overrideWindowSize() const { return m_overrideWindowSize; }

    void setOverrideMaxMemMiB(int maxMemMiB) { m_overrideMaxMemMiB = maxMemMiB; }
    int overrideMaxMemMiB() const { return m_overrideMaxMemMiB; }

    void setIsolateSaves(bool isolate) { m_isolateSaves = isolate; }
    bool isolateSaves() const { return m_isolateSaves; }

    void setSessionProxy(const CustomProxySpec& proxy) { m_sessionProxy = proxy; }
    const CustomProxySpec& sessionProxy() const { return m_sessionProxy; }
    bool effectiveProxyEndpoint(QString& hostOut, quint16& portOut, QString* displayOut = nullptr);
    MinecraftTarget::Ptr effectiveGameTarget(const MinecraftTarget::Ptr& originalTarget, QString* tunnelLogOut = nullptr);
    void stopProxyRelay();

    QString defaultSessionLogPath() const;
    bool writeSessionLog(const QString& targetFilePath = QString()) const;

    void setPid(qint64 pid)
    {
        m_pid = pid;
        if (pid > 0) {
            m_gameStarted = true;
        }
    }

    qint64 pid() const { return m_pid; }
    State launchState() const { return state; }
    bool hadGameProcessStarted() const { return m_gameStarted; }
    QDateTime startedAt() const { return m_startedAt; }
    qint64 elapsedSeconds() const;

    /**
     * @brief prepare the process for launch (for multi-stage launch)
     */
    virtual void executeTask() override;

    /**
     * @brief launch the armed instance
     */
    void proceed();

    /**
     * @brief abort launch
     */
    bool abort() override;

    bool canAbort() const override;

    shared_qobject_ptr<LogModel> getLogModel();

   public:
    QString substituteVariables(QString& cmd, bool isLaunch = false) const;
    QString censorPrivateInfo(QString in);

   protected: /* methods */
    virtual void emitFailed(QString reason) override;
    virtual void emitSucceeded() override;
    virtual void emitAborted() override;

   signals:
    /**
     * @brief emitted when the launch preparations are done
     */
    void readyForLaunch();

    void requestProgress(Task* task);

    void requestLogging();

    void sessionStateChanged();
    void logLineAdded(const QString& line, MessageLevel level);

   public slots:
    void onLogLines(const QStringList& lines, MessageLevel defaultLevel = MessageLevel::Launcher);
    void onLogLine(QString line, MessageLevel defaultLevel = MessageLevel::Launcher);
    void onReadyForLaunch();
    void onStepFinished();
    void onProgressReportingRequested();

   private: /*methods */
    void finalizeSteps(bool successful, const QString& error);
    void scheduleAutoSaveLog();
    void flushAutoSaveLog();

   protected:
    bool parseXmlLogs(QString const& line, MessageLevel level);

   protected: /* data */
    MinecraftInstance* m_instance;
    shared_qobject_ptr<LogModel> m_logModel;
    QList<shared_qobject_ptr<LaunchStep>> m_steps;
    QMap<QString, QString> m_censorFilter;
    int currentStep = -1;
    State state = NotStarted;
    qint64 m_pid = -1;
    LogParser m_stdoutParser;
    LogParser m_stderrParser;
    QString m_sessionId;
    int m_sessionIndex = 1;
    QString m_accountDisplayName;
    bool m_isOverlaySession = false;
    bool m_sessionActive = true;
    QString m_effectiveGameRoot;
    QString m_effectiveNativePath;
    QSize m_overrideWindowSize;
    int m_overrideMaxMemMiB = 0;
    bool m_isolateSaves = false;
    bool m_gameStarted = false;
    QDateTime m_startedAt;
    QDateTime m_finishedAt;
    QTimer* m_autoSaveTimer = nullptr;
    CustomProxySpec m_sessionProxy;
    std::unique_ptr<LocalSocks5Relay> m_proxyRelay;
    std::unique_ptr<LocalGameServerTunnel> m_gameTunnel;
};
