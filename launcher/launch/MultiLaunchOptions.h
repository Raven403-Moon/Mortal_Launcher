// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>
#include <cstdint>

#include "LaunchMode.h"
#include "minecraft/auth/MinecraftAccount.h"
#include "minecraft/launch/MinecraftTarget.h"

class AccountList;

struct SavedServerEntry {
    QString name;
    QString address;
};

struct MultiLaunchOptions {
    static constexpr int kMaxAutoRestartAttempts = 3;
    static constexpr int kDefaultProxyConnectWindowSec = 25;

    QList<MinecraftAccountPtr> accounts;
    int copiesPerAccount = 1;
    LaunchMode mode = LaunchMode::Normal;
    int staggerDelayMs = 400;
    MinecraftTarget::Ptr targetToJoin;
    QString serverAddress;
    QString offlineName;
    bool autoNumberOfflineNames = true;
    QSize windowSizeOverride;
    int maxMemOverrideMiB = 0;
    bool isolateSaves = false;
    bool autoTileWindows = false;
    bool autoRestartOnCrash = false;
    bool useCustomProxies = false;
    QString customProxiesText;
    bool sortProxiesByLatency = true;
    bool autoFailoverProxy = true;
    int proxyFailoverMaxRetries = 3;
    int proxyConnectWindowSec = kDefaultProxyConnectWindowSec;

    static MinecraftTarget::Ptr parseServerTarget(const QString& address, QString* errorMsg = nullptr);
    static QList<SavedServerEntry> loadSavedServers(const QString& gameRoot);
    static int recommendedSafeSessionRamMiB(uint64_t totalRamMiB, uint64_t availableRamMiB, int totalSessions, int configuredMaxMiB);
    static bool computeRamBudgetWarning(uint64_t availableRamMiB, uint64_t totalRamMiB, int totalSessions, int perSessionMaxMiB);
};

struct MultiLaunchPreset {
    QString name;
    QStringList accountIds;
    int copiesPerAccount = 1;
    LaunchMode mode = LaunchMode::Normal;
    int staggerDelayMs = 400;
    QString serverAddress;
    QString offlineName;
    bool autoNumberOfflineNames = true;
    QSize windowSizeOverride;
    int maxMemOverrideMiB = 0;
    bool isolateSaves = false;
    bool autoTileWindows = false;
    bool autoRestartOnCrash = false;
    bool useCustomProxies = false;
    QString customProxiesText;
    bool sortProxiesByLatency = true;
    bool autoFailoverProxy = true;
    int proxyFailoverMaxRetries = 3;

    MultiLaunchOptions toOptions(AccountList* accountList) const;
    static MultiLaunchPreset fromOptions(const QString& presetName, const MultiLaunchOptions& opts);
    static QString sanitizePresetName(const QString& rawName);
    static QString presetsFilePath(const QString& instanceRoot);
    static QList<MultiLaunchPreset> loadPresets(const QString& instanceRoot);
    static bool savePresets(const QString& instanceRoot, const QList<MultiLaunchPreset>& presets);
};
