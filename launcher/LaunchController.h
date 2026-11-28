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
#include <BaseInstance.h>
#include <QPointer>
#include <tools/BaseProfiler.h>

#include "LaunchMode.h"
#include "launch/MultiLaunchOptions.h"
#include "minecraft/auth/MinecraftAccount.h"
#include "minecraft/launch/MinecraftTarget.h"
#include "net/SessionProxyManager.h"

class InstanceWindow;

enum class LaunchDecision { Undecided, Continue, Abort };

class LaunchController : public Task {
    Q_OBJECT
   public:
    void executeTask() override;

    LaunchController();
    ~LaunchController() override = default;

    void setInstance(BaseInstance* instance) { m_instance = instance; }

    BaseInstance* instance() const { return m_instance; }

    void setLaunchMode(const LaunchMode mode) { m_wantedLaunchMode = mode; }

    void setOfflineName(const QString& offlineName) { m_offlineName = offlineName; }

    void setProfiler(BaseProfilerFactory* profiler) { m_profiler = profiler; }

    void setParentWidget(QWidget* widget) { m_parentWidget = widget; }

    void setTargetToJoin(MinecraftTarget::Ptr targetToJoin) { m_targetToJoin = std::move(targetToJoin); }

    void setAccountToUse(MinecraftAccountPtr accountToUse) { m_accountToUse = std::move(accountToUse); }

    void setWindowSizeOverride(const QSize& size) { m_windowSizeOverride = size; }
    QSize windowSizeOverride() const { return m_windowSizeOverride; }

    void setMaxMemOverrideMiB(int maxMemMiB) { m_maxMemOverrideMiB = maxMemMiB; }
    int maxMemOverrideMiB() const { return m_maxMemOverrideMiB; }

    void setIsolateSaves(bool isolate) { m_isolateSaves = isolate; }
    bool isolateSaves() const { return m_isolateSaves; }

    void setAutoRestartRemaining(int remaining) { m_autoRestartRemaining = remaining; }
    int autoRestartRemaining() const { return m_autoRestartRemaining; }

    void setAutoTileBatch(bool autoTile) { m_autoTileBatch = autoTile; }
    bool autoTileBatch() const { return m_autoTileBatch; }

    void setProxyCandidates(const QList<CustomProxySpec>& candidates) { m_proxyCandidates = candidates; }
    const QList<CustomProxySpec>& proxyCandidates() const { return m_proxyCandidates; }

    void setProxyIndex(int index) { m_proxyIndex = index; }
    int proxyIndex() const { return m_proxyIndex; }

    void setProxyFailoverRemaining(int remaining) { m_proxyFailoverRemaining = remaining; }
    int proxyFailoverRemaining() const { return m_proxyFailoverRemaining; }

    void setProxyConnectWindowSec(int seconds) { m_proxyConnectWindowSec = seconds; }
    int proxyConnectWindowSec() const { return m_proxyConnectWindowSec; }

    bool wasProxyFailoverTriggered() const { return m_proxyFailoverTriggered; }

    LaunchMode launchMode() const { return m_wantedLaunchMode; }
    QString offlineName() const { return m_offlineName; }
    MinecraftTarget::Ptr targetToJoin() const { return m_targetToJoin; }
    MinecraftAccountPtr accountToUse() const { return m_accountToUse; }
    bool wasAbortedByUser() const { return m_abortedByUser; }

    QString id() const { return m_instance->id(); }

    LaunchTask* launchTask() const { return m_launcher; }

    bool abort() override { return abort(false); }
    bool abort(bool skipConfirmation);

   private:
    void login();
    void launchInstance();
    void decideAccount();
    LaunchDecision decideLaunchMode();
    bool askPlayDemo() const;
    QString askOfflineName(const QString& playerName, bool* ok = nullptr);
    bool reauthenticateAccount(const MinecraftAccountPtr& account, const QString& reason);

   private slots:
    void readyForLaunch();

    void onSucceeded();
    void onFailed(QString reason);
    void onProgressRequested(Task* task) const;

   private:
    LaunchMode m_wantedLaunchMode = LaunchMode::Normal;
    LaunchMode m_actualLaunchMode = LaunchMode::Normal;
    BaseProfilerFactory* m_profiler = nullptr;
    QString m_offlineName;
    BaseInstance* m_instance = nullptr;
    QPointer<QWidget> m_parentWidget;
    InstanceWindow* m_console = nullptr;
    MinecraftAccountPtr m_accountToUse = nullptr;
    AuthSessionPtr m_session = nullptr;
    LaunchTask* m_launcher = nullptr;
    MinecraftTarget::Ptr m_targetToJoin = nullptr;
    QSize m_windowSizeOverride;
    int m_maxMemOverrideMiB = 0;
    bool m_isolateSaves = false;
    int m_autoRestartRemaining = 0;
    bool m_autoTileBatch = false;
    bool m_abortedByUser = false;
    QList<CustomProxySpec> m_proxyCandidates;
    int m_proxyIndex = 0;
    int m_proxyFailoverRemaining = 0;
    int m_proxyConnectWindowSec = MultiLaunchOptions::kDefaultProxyConnectWindowSec;
    bool m_proxyFailoverTriggered = false;
};
