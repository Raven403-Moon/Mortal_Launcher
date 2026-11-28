// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <functional>

#include "launch/LaunchStep.h"

/**
 * Serializes heavy shared pre-launch preparation across concurrent game sessions
 * so shared runtime/library/asset downloads and checks never race on disk.
 */
class LaunchPrepGate : public QObject {
    Q_OBJECT

   public:
    explicit LaunchPrepGate(QObject* parent = nullptr);

    void acquire(QObject* token, std::function<void()> onGranted);
    void release(QObject* token);

    QObject* activeToken() const { return m_active.data(); }
    int waitingCount() const { return m_waiting.size(); }

   signals:
    void queueChanged();

   private slots:
    void onTokenDestroyed(QObject* token);

   private:
    struct Entry {
        QPointer<QObject> token;
        std::function<void()> onGranted;
    };

    void advanceQueue();

    bool m_hasActive = false;
    QPointer<QObject> m_active;
    QList<Entry> m_waiting;
};

/**
 * Launch step that acquires a LaunchPrepGate slot before downloading/checking
 * shared runtimes, libraries, or game assets.
 */
class LaunchPrepWaitStep : public LaunchStep {
    Q_OBJECT

   public:
    explicit LaunchPrepWaitStep(LaunchTask* parent, LaunchPrepGate* gate);
    ~LaunchPrepWaitStep() override = default;

    void executeTask() override;
    bool canAbort() const override { return true; }
    bool abort() override;

   private:
    LaunchPrepGate* m_gate = nullptr;
};
