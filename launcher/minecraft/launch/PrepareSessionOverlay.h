// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QString>

#include "launch/LaunchStep.h"

class PrepareSessionOverlay : public LaunchStep {
    Q_OBJECT

   public:
    explicit PrepareSessionOverlay(LaunchTask* parent, QString masterGameRoot, QString sessionGameRoot, QString sessionNativePath);
    ~PrepareSessionOverlay() override = default;

    void executeTask() override;
    void finalize() override;
    bool canAbort() const override { return false; }

    void setIsolateSaves(bool isolate) { m_isolateSaves = isolate; }
    bool isolateSaves() const { return m_isolateSaves; }

   private:
    bool linkOrCopyDirectory(const QString& srcDir, const QString& dstDir);

    QString m_masterGameRoot;
    QString m_sessionGameRoot;
    QString m_sessionNativePath;
    bool m_isolateSaves = false;
};
