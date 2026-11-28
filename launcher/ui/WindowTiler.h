// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QList>
#include <QRect>
#include <QtTypes>

class WindowTiler {
   public:
    static QList<QRect> computeGridRects(const QRect& workArea, int count, int gapPx = 4);
    static QRect primaryWorkAreaPixels();
    static int tileWindowsForPids(const QList<qint64>& pids, const QRect& workArea = QRect());
    static bool focusWindowForPid(qint64 pid);
    static bool hasWindowForPid(qint64 pid);
    static qint64 queryProcessMemoryBytes(qint64 pid);
};
