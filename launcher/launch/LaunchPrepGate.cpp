// SPDX-License-Identifier: GPL-3.0-only

#include "LaunchPrepGate.h"

#include <QTimer>
#include <utility>

#include "launch/LaunchTask.h"

LaunchPrepGate::LaunchPrepGate(QObject* parent) : QObject(parent) {}

void LaunchPrepGate::acquire(QObject* token, std::function<void()> onGranted)
{
    if (!token) {
        if (onGranted) {
            onGranted();
        }
        return;
    }

    if (m_active.data() == token) {
        if (onGranted) {
            onGranted();
        }
        return;
    }

    for (const auto& entry : m_waiting) {
        if (entry.token.data() == token) {
            return;
        }
    }

    connect(token, &QObject::destroyed, this, &LaunchPrepGate::onTokenDestroyed, Qt::UniqueConnection);

    if (!m_hasActive || m_active.isNull()) {
        m_hasActive = true;
        m_active = token;
        emit queueChanged();
        if (onGranted) {
            onGranted();
        }
        return;
    }

    m_waiting.append({ token, std::move(onGranted) });
    emit queueChanged();
}

void LaunchPrepGate::onTokenDestroyed(QObject* token)
{
    release(token);
}

void LaunchPrepGate::release(QObject* token)
{
    if (!token) {
        return;
    }

    bool changed = false;
    for (int i = m_waiting.size() - 1; i >= 0; --i) {
        if (m_waiting[i].token.isNull() || m_waiting[i].token.data() == token) {
            m_waiting.removeAt(i);
            changed = true;
        }
    }

    if (m_hasActive && (m_active.data() == token || m_active.isNull())) {
        m_hasActive = false;
        m_active.clear();
        changed = true;
        advanceQueue();
    } else if (changed) {
        emit queueChanged();
    }
}

void LaunchPrepGate::advanceQueue()
{
    while (!m_waiting.isEmpty()) {
        Entry next = m_waiting.takeFirst();
        if (next.token.isNull()) {
            continue;
        }
        m_hasActive = true;
        m_active = next.token;
        emit queueChanged();
        auto callback = std::move(next.onGranted);
        auto tokenGuard = next.token;
        QTimer::singleShot(0, this, [callback = std::move(callback), tokenGuard]() {
            if (!tokenGuard.isNull() && callback) {
                callback();
            }
        });
        return;
    }
    m_hasActive = false;
    m_active.clear();
    emit queueChanged();
}

LaunchPrepWaitStep::LaunchPrepWaitStep(LaunchTask* parent, LaunchPrepGate* gate) : LaunchStep(parent), m_gate(gate) {}

void LaunchPrepWaitStep::executeTask()
{
    if (!m_gate || !m_parent) {
        emitSucceeded();
        return;
    }

    if (m_gate->activeToken() != nullptr && m_gate->activeToken() != m_parent) {
        emit logLine(tr("Waiting for another session to finish shared Java/asset preparation..."), MessageLevel::Launcher);
    }

    m_gate->acquire(m_parent, [this, guard = QPointer<LaunchPrepWaitStep>(this)]() {
        if (!guard || !isRunning()) {
            return;
        }
        emitSucceeded();
    });
}

bool LaunchPrepWaitStep::abort()
{
    if (m_gate && m_parent) {
        m_gate->release(m_parent);
    }
    emitAborted();
    return true;
}
