// SPDX-License-Identifier: GPL-3.0-only

#include "MultiLaunchOptions.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include "FileSystem.h"
#include "minecraft/auth/AccountList.h"
#include "net/SessionProxyManager.h"

#include <io/stream_reader.h>
#include <tag_compound.h>
#include <tag_list.h>
#include <tag_string.h>
#include <sstream>

MinecraftTarget::Ptr MultiLaunchOptions::parseServerTarget(const QString& address, QString* errorMsg)
{
    const QString trimmed = address.trimmed();
    if (trimmed.isEmpty()) {
        return nullptr;
    }

    if (trimmed.startsWith('-')) {
        if (errorMsg) {
            *errorMsg = QObject::tr("Server address cannot start with '-'.");
        }
        return nullptr;
    }

    // Reject whitespace, control chars, or shell/path metacharacters before passing into game args.
    for (const QChar ch : trimmed) {
        if (ch.isSpace() || ch.unicode() < 0x20 || ch == '"' || ch == '\'' || ch == ';' || ch == '&' || ch == '|' || ch == '`' ||
            ch == '$' || ch == '\\') {
            if (errorMsg) {
                *errorMsg = QObject::tr("Server address contains unsupported characters or whitespace.");
            }
            return nullptr;
        }
    }

    if (trimmed.length() > 260) {
        if (errorMsg) {
            *errorMsg = QObject::tr("Server address is too long.");
        }
        return nullptr;
    }

    const MinecraftTarget parsed = MinecraftTarget::parse(trimmed, false);
    if (parsed.address.isEmpty() || parsed.port == 0) {
        if (errorMsg) {
            *errorMsg = QObject::tr("Invalid server address format. Expected host or host:port.");
        }
        return nullptr;
    }

    return std::make_shared<MinecraftTarget>(parsed);
}

QList<SavedServerEntry> MultiLaunchOptions::loadSavedServers(const QString& gameRoot)
{
    QList<SavedServerEntry> servers;
    if (gameRoot.isEmpty()) {
        return servers;
    }

    const QString serversDatPath = FS::PathCombine(gameRoot, QStringLiteral("servers.dat"));
    QFile file(serversDatPath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return servers;
    }

    const QByteArray raw = file.readAll();
    if (raw.isEmpty()) {
        return servers;
    }

    try {
        std::istringstream stream(std::string(raw.constData(), static_cast<size_t>(raw.size())));
        auto pair = nbt::io::read_compound(stream);
        if (!pair.second || !pair.second->has_key("servers", nbt::tag_type::List)) {
            return servers;
        }
        auto& list = pair.second->at("servers").as<nbt::tag_list>();
        for (const auto& val : list) {
            if (val.get_type() != nbt::tag_type::Compound) {
                continue;
            }
            const auto& entry = val.as<nbt::tag_compound>();
            if (!entry.has_key("ip", nbt::tag_type::String)) {
                continue;
            }
            const QString ip = QString::fromStdString(entry.at("ip").as<nbt::tag_string>().get()).trimmed();
            if (ip.isEmpty()) {
                continue;
            }
            QString name = ip;
            if (entry.has_key("name", nbt::tag_type::String)) {
                const QString parsedName = QString::fromStdString(entry.at("name").as<nbt::tag_string>().get()).trimmed();
                if (!parsedName.isEmpty()) {
                    name = parsedName;
                }
            }
            servers.append({ name, ip });
        }
    } catch (const std::exception&) {
        return {};
    }
    return servers;
}

int MultiLaunchOptions::recommendedSafeSessionRamMiB(uint64_t totalRamMiB,
                                                     uint64_t availableRamMiB,
                                                     int totalSessions,
                                                     int configuredMaxMiB)
{
    const int safeConfigured = configuredMaxMiB > 0 ? qMax(512, configuredMaxMiB) : 4096;
    uint64_t budgetMiB = 0;
    if (availableRamMiB > 0) {
        budgetMiB = (availableRamMiB * 85) / 100;
    } else if (totalRamMiB > 0) {
        budgetMiB = (totalRamMiB * 75) / 100;
    } else {
        return safeConfigured;
    }

    const uint64_t perSessionRaw = budgetMiB / static_cast<uint64_t>(qMax(1, totalSessions));
    const int clampedRaw = static_cast<int>(qMin<uint64_t>(perSessionRaw, 65536));
    const int perSessionRounded = qMax(512, (clampedRaw / 64) * 64);
    return qMin(safeConfigured, perSessionRounded);
}

bool MultiLaunchOptions::computeRamBudgetWarning(uint64_t availableRamMiB,
                                                 uint64_t totalRamMiB,
                                                 int totalSessions,
                                                 int perSessionMaxMiB)
{
    const uint64_t budgetMiB =
        availableRamMiB > 0 ? (availableRamMiB * 85) / 100 : (totalRamMiB > 0 ? (totalRamMiB * 75) / 100 : 0);
    if (budgetMiB == 0) {
        return false;
    }
    const uint64_t estimatedMiB = static_cast<uint64_t>(qMax(1, totalSessions)) * static_cast<uint64_t>(qMax(256, perSessionMaxMiB));
    return estimatedMiB > budgetMiB;
}

QString MultiLaunchPreset::sanitizePresetName(const QString& rawName)
{
    QString cleaned;
    cleaned.reserve(rawName.size());
    for (const QChar ch : rawName) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F) {
            continue;
        }
        cleaned.append(ch);
    }
    cleaned = cleaned.trimmed();
    if (cleaned.length() > 64) {
        cleaned.truncate(64);
    }
    return cleaned;
}

QString MultiLaunchPreset::presetsFilePath(const QString& instanceRoot)
{
    if (instanceRoot.isEmpty()) {
        return {};
    }
    return FS::PathCombine(instanceRoot, QStringLiteral("multilaunch_presets.json"));
}

MultiLaunchOptions MultiLaunchPreset::toOptions(AccountList* accountList) const
{
    MultiLaunchOptions opts;
    opts.copiesPerAccount = qBound(1, copiesPerAccount, 16);
    opts.mode = mode;
    opts.staggerDelayMs = qBound(0, staggerDelayMs, 5000);
    opts.serverAddress = serverAddress.trimmed();
    opts.targetToJoin = MultiLaunchOptions::parseServerTarget(opts.serverAddress);
    opts.offlineName = offlineName.trimmed();
    opts.autoNumberOfflineNames = autoNumberOfflineNames;
    opts.windowSizeOverride = windowSizeOverride;
    opts.maxMemOverrideMiB = maxMemOverrideMiB > 0 ? qBound(512, maxMemOverrideMiB, 65536) : 0;
    opts.isolateSaves = isolateSaves;
    opts.autoTileWindows = autoTileWindows;
    opts.autoRestartOnCrash = autoRestartOnCrash;
    opts.useCustomProxies = useCustomProxies;
    opts.customProxiesText = customProxiesText;
    opts.sortProxiesByLatency = sortProxiesByLatency;
    opts.autoFailoverProxy = autoFailoverProxy;
    opts.proxyFailoverMaxRetries = qBound(0, proxyFailoverMaxRetries, 5);

    if (accountList && opts.mode != LaunchMode::Demo) {
        for (const QString& wantedId : accountIds) {
            for (int i = 0; i < accountList->count(); ++i) {
                const auto acc = accountList->at(i);
                if (!acc) {
                    continue;
                }
                if (acc->profileId() == wantedId || acc->internalId() == wantedId) {
                    if (!opts.accounts.contains(acc)) {
                        opts.accounts.append(acc);
                    }
                    break;
                }
            }
        }
    }
    return opts;
}

MultiLaunchPreset MultiLaunchPreset::fromOptions(const QString& presetName, const MultiLaunchOptions& opts)
{
    MultiLaunchPreset preset;
    preset.name = sanitizePresetName(presetName);
    preset.copiesPerAccount = qBound(1, opts.copiesPerAccount, 16);
    preset.mode = opts.mode;
    preset.staggerDelayMs = qBound(0, opts.staggerDelayMs, 5000);
    preset.serverAddress = opts.serverAddress.trimmed();
    preset.offlineName = opts.offlineName.trimmed();
    preset.autoNumberOfflineNames = opts.autoNumberOfflineNames;
    preset.windowSizeOverride = opts.windowSizeOverride;
    preset.maxMemOverrideMiB = opts.maxMemOverrideMiB > 0 ? qBound(512, opts.maxMemOverrideMiB, 65536) : 0;
    preset.isolateSaves = opts.isolateSaves;
    preset.autoTileWindows = opts.autoTileWindows;
    preset.autoRestartOnCrash = opts.autoRestartOnCrash;
    preset.useCustomProxies = opts.useCustomProxies;
    preset.customProxiesText = CustomProxySpec::stripCredentialsFromList(opts.customProxiesText);
    preset.sortProxiesByLatency = opts.sortProxiesByLatency;
    preset.autoFailoverProxy = opts.autoFailoverProxy;
    preset.proxyFailoverMaxRetries = qBound(0, opts.proxyFailoverMaxRetries, 5);

    for (const auto& acc : opts.accounts) {
        if (!acc) {
            continue;
        }
        const QString id = !acc->profileId().isEmpty() ? acc->profileId() : acc->internalId();
        if (!id.isEmpty() && !preset.accountIds.contains(id)) {
            preset.accountIds.append(id);
        }
    }
    return preset;
}

QList<MultiLaunchPreset> MultiLaunchPreset::loadPresets(const QString& instanceRoot)
{
    QList<MultiLaunchPreset> result;
    const QString path = presetsFilePath(instanceRoot);
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return result;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return result;
    }

    const QJsonArray arr = doc.object().value(QStringLiteral("presets")).toArray();
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        const QString cleanName = sanitizePresetName(obj.value(QStringLiteral("name")).toString());
        if (cleanName.isEmpty()) {
            continue;
        }

        MultiLaunchPreset preset;
        preset.name = cleanName;
        for (const QJsonValue& accVal : obj.value(QStringLiteral("accountIds")).toArray()) {
            const QString id = accVal.toString().trimmed();
            if (!id.isEmpty()) {
                preset.accountIds.append(id);
            }
        }
        preset.copiesPerAccount = qBound(1, obj.value(QStringLiteral("copiesPerAccount")).toInt(1), 16);
        const int modeInt = obj.value(QStringLiteral("mode")).toInt(static_cast<int>(LaunchMode::Normal));
        if (modeInt >= static_cast<int>(LaunchMode::Normal) && modeInt <= static_cast<int>(LaunchMode::Demo)) {
            preset.mode = static_cast<LaunchMode>(modeInt);
        }
        preset.staggerDelayMs = qBound(0, obj.value(QStringLiteral("staggerDelayMs")).toInt(400), 5000);
        preset.serverAddress = obj.value(QStringLiteral("serverAddress")).toString().trimmed();
        preset.offlineName = obj.value(QStringLiteral("offlineName")).toString().trimmed();
        preset.autoNumberOfflineNames = obj.value(QStringLiteral("autoNumberOfflineNames")).toBool(true);

        const int winW = obj.value(QStringLiteral("windowWidth")).toInt(0);
        const int winH = obj.value(QStringLiteral("windowHeight")).toInt(0);
        if (winW > 0 && winH > 0) {
            preset.windowSizeOverride = QSize(winW, winH);
        }

        const int maxMem = obj.value(QStringLiteral("maxMemOverrideMiB")).toInt(0);
        preset.maxMemOverrideMiB = maxMem > 0 ? qBound(512, maxMem, 65536) : 0;
        preset.isolateSaves = obj.value(QStringLiteral("isolateSaves")).toBool(false);
        preset.autoTileWindows = obj.value(QStringLiteral("autoTileWindows")).toBool(false);
        preset.autoRestartOnCrash = obj.value(QStringLiteral("autoRestartOnCrash")).toBool(false);
        preset.useCustomProxies = obj.value(QStringLiteral("useCustomProxies")).toBool(false);
        preset.customProxiesText = obj.value(QStringLiteral("customProxiesText")).toString();
        preset.sortProxiesByLatency = obj.value(QStringLiteral("sortProxiesByLatency")).toBool(true);
        preset.autoFailoverProxy = obj.value(QStringLiteral("autoFailoverProxy")).toBool(true);
        preset.proxyFailoverMaxRetries = qBound(0, obj.value(QStringLiteral("proxyFailoverMaxRetries")).toInt(3), 5);

        result.append(preset);
    }
    return result;
}

bool MultiLaunchPreset::savePresets(const QString& instanceRoot, const QList<MultiLaunchPreset>& presets)
{
    const QString path = presetsFilePath(instanceRoot);
    if (path.isEmpty() || !FS::ensureFilePathExists(path)) {
        return false;
    }

    QJsonArray arr;
    for (const MultiLaunchPreset& preset : presets) {
        const QString cleanName = sanitizePresetName(preset.name);
        if (cleanName.isEmpty()) {
            continue;
        }
        QJsonObject obj;
        obj.insert(QStringLiteral("name"), cleanName);
        obj.insert(QStringLiteral("accountIds"), QJsonArray::fromStringList(preset.accountIds));
        obj.insert(QStringLiteral("copiesPerAccount"), qBound(1, preset.copiesPerAccount, 16));
        obj.insert(QStringLiteral("mode"), static_cast<int>(preset.mode));
        obj.insert(QStringLiteral("staggerDelayMs"), qBound(0, preset.staggerDelayMs, 5000));
        obj.insert(QStringLiteral("serverAddress"), preset.serverAddress.trimmed());
        obj.insert(QStringLiteral("offlineName"), preset.offlineName.trimmed());
        obj.insert(QStringLiteral("autoNumberOfflineNames"), preset.autoNumberOfflineNames);
        obj.insert(QStringLiteral("windowWidth"), preset.windowSizeOverride.isValid() ? preset.windowSizeOverride.width() : 0);
        obj.insert(QStringLiteral("windowHeight"), preset.windowSizeOverride.isValid() ? preset.windowSizeOverride.height() : 0);
        obj.insert(QStringLiteral("maxMemOverrideMiB"), preset.maxMemOverrideMiB > 0 ? qBound(512, preset.maxMemOverrideMiB, 65536) : 0);
        obj.insert(QStringLiteral("isolateSaves"), preset.isolateSaves);
        obj.insert(QStringLiteral("autoTileWindows"), preset.autoTileWindows);
        obj.insert(QStringLiteral("autoRestartOnCrash"), preset.autoRestartOnCrash);
        obj.insert(QStringLiteral("useCustomProxies"), preset.useCustomProxies);
        obj.insert(QStringLiteral("customProxiesText"), CustomProxySpec::stripCredentialsFromList(preset.customProxiesText));
        obj.insert(QStringLiteral("sortProxiesByLatency"), preset.sortProxiesByLatency);
        obj.insert(QStringLiteral("autoFailoverProxy"), preset.autoFailoverProxy);
        obj.insert(QStringLiteral("proxyFailoverMaxRetries"), qBound(0, preset.proxyFailoverMaxRetries, 5));
        arr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), 1);
    root.insert(QStringLiteral("presets"), arr);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}
