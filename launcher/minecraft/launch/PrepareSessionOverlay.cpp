// SPDX-License-Identifier: GPL-3.0-only

#include "PrepareSessionOverlay.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

#include "Application.h"
#include "FileSystem.h"
#include "Filter.h"
#include "icons/IconList.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"

PrepareSessionOverlay::PrepareSessionOverlay(LaunchTask* parent,
                                             QString masterGameRoot,
                                             QString sessionGameRoot,
                                             QString sessionNativePath)
    : LaunchStep(parent)
    , m_masterGameRoot(std::move(masterGameRoot))
    , m_sessionGameRoot(std::move(sessionGameRoot))
    , m_sessionNativePath(std::move(sessionNativePath))
{}

bool PrepareSessionOverlay::linkOrCopyDirectory(const QString& srcDir, const QString& dstDir)
{
    QString err;
    if (FS::createJunction(srcDir, dstDir, &err)) {
        return true;
    }

    emit logLine(QString("Junction fallback to copy for '%1' (%2)").arg(QFileInfo(srcDir).fileName(), err), MessageLevel::Warning);
    FS::copy copier(srcDir, dstDir);
    copier.overwrite(true);
    return copier();
}

void PrepareSessionOverlay::executeTask()
{
    auto* instance = m_parent->instance();
    if (!instance) {
        emitFailed(tr("No instance available for session overlay."));
        return;
    }

    // Ensure clean state before preparing overlay directory.
    if (QFileInfo::exists(m_sessionGameRoot) && !FS::removeSessionOverlay(m_sessionGameRoot)) {
        emitFailed(tr("Failed to clean existing session folder: %1").arg(m_sessionGameRoot));
        return;
    }

    if (!FS::ensureFolderPathExists(m_sessionGameRoot) || !FS::ensureFolderPathExists(m_sessionNativePath)) {
        emitFailed(tr("Failed to create session overlay directories."));
        return;
    }

    if (auto* app = APPLICATION_DYN; app && app->icons()) {
        app->icons()->saveIcon(instance->iconKey(), FS::PathCombine(m_sessionGameRoot, "icon.png"), "PNG");
    }

    const bool isolateSaves = m_isolateSaves || (m_parent && m_parent->isolateSaves());
    QStringList sharedDirs = { "mods",       "coremods",   "nilmods",   "resourcepacks", "texturepacks",
                               "shaderpacks", "datapacks",  "resources", "screenshots" };
    if (!isolateSaves) {
        sharedDirs.append(QStringLiteral("saves"));
    } else {
        FS::ensureFolderPathExists(FS::PathCombine(m_sessionGameRoot, "saves"));
    }
    for (const QString& dirName : sharedDirs) {
        const QString srcPath = FS::PathCombine(m_masterGameRoot, dirName);
        if (!QFileInfo::exists(srcPath) || !QFileInfo(srcPath).isDir()) {
            continue;
        }
        const QString dstPath = FS::PathCombine(m_sessionGameRoot, dirName);
        if (!linkOrCopyDirectory(srcPath, dstPath)) {
            emitFailed(tr("Failed to attach shared folder '%1' for session overlay.").arg(dirName));
            return;
        }
    }

    const QStringList copiedFiles = { "options.txt", "optionsof.txt", "optionsshaders.txt", "servers.dat" };
    for (const QString& fileName : copiedFiles) {
        const QString srcFile = FS::PathCombine(m_masterGameRoot, fileName);
        if (!QFileInfo::exists(srcFile) || !QFileInfo(srcFile).isFile()) {
            continue;
        }
        const QString dstFile = FS::PathCombine(m_sessionGameRoot, fileName);
        QFile::remove(dstFile);
        if (!QFile::copy(srcFile, dstFile)) {
            emit logLine(QString("Warning: could not copy '%1' into session overlay.").arg(fileName), MessageLevel::Warning);
        }
    }

    const QStringList copiedDirs = { "config", "defaultconfigs" };
    auto lockFilter = Filters::regexp(QRegularExpression("(^|[\\\\/])[^\\\\/]+\\.lock$", QRegularExpression::CaseInsensitiveOption));
    for (const QString& dirName : copiedDirs) {
        const QString srcPath = FS::PathCombine(m_masterGameRoot, dirName);
        if (!QFileInfo::exists(srcPath) || !QFileInfo(srcPath).isDir()) {
            continue;
        }
        const QString dstPath = FS::PathCombine(m_sessionGameRoot, dirName);
        FS::copy copier(srcPath, dstPath);
        copier.overwrite(true);
        copier.matcher(lockFilter);
        if (!copier()) {
            emit logLine(QString("Warning: some files in '%1' could not be copied into session overlay.").arg(dirName),
                         MessageLevel::Warning);
        }
    }

    emit logLine(QString("Prepared isolated session overlay: %1\n").arg(m_sessionGameRoot), MessageLevel::Launcher);
    emitSucceeded();
}

void PrepareSessionOverlay::finalize()
{
    auto cleanupWithRetry = [](const QString& path) {
        if (path.isEmpty() || FS::removeSessionOverlay(path)) {
            return;
        }
        if (auto* app = QCoreApplication::instance()) {
            QTimer::singleShot(500, app, [path] {
                if (!FS::removeSessionOverlay(path)) {
                    qWarning() << "Could not fully remove session directory after retry:" << path;
                }
            });
        }
    };

    cleanupWithRetry(m_sessionGameRoot);
    cleanupWithRetry(m_sessionNativePath);
}
