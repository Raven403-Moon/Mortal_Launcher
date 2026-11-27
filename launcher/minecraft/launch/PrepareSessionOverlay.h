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

   private:
    bool linkOrCopyDirectory(const QString& srcDir, const QString& dstDir);

    QString m_masterGameRoot;
    QString m_sessionGameRoot;
    QString m_sessionNativePath;
};
