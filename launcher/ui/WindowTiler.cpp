// SPDX-License-Identifier: GPL-3.0-only

#include "WindowTiler.h"

#include <QGuiApplication>
#include <QScreen>
#include <cmath>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

QList<QRect> WindowTiler::computeGridRects(const QRect& workArea, int count, int gapPx)
{
    QList<QRect> rects;
    if (count <= 0 || workArea.width() <= 0 || workArea.height() <= 0) {
        return rects;
    }

    int rows = 1;
    int cols = 1;
    if (count == 2) {
        rows = 1;
        cols = 2;
    } else if (count <= 4) {
        rows = 2;
        cols = 2;
    } else if (count <= 6) {
        rows = 2;
        cols = 3;
    } else if (count <= 8) {
        rows = 2;
        cols = 4;
    } else if (count > 8) {
        cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
        rows = static_cast<int>(std::ceil(static_cast<double>(count) / cols));
    }

    const int safeGap = qMax(0, gapPx);
    int cursor = 0;
    const int availH = qMax(rows, workArea.height() - safeGap * (rows + 1));
    const int cellH = qMax(qMin(workArea.height(), 120), availH / rows);

    for (int r = 0; r < rows && cursor < count; ++r) {
        const int remaining = count - cursor;
        const int remainingRows = rows - r;
        const int colsInRow = (remaining + remainingRows - 1) / remainingRows;

        const int availW = qMax(colsInRow, workArea.width() - safeGap * (colsInRow + 1));
        const int cellW = qMax(qMin(workArea.width(), 160), availW / colsInRow);
        const int y = workArea.y() + safeGap + r * (cellH + safeGap);
        const int h = (r == rows - 1) ? qMax(cellH, workArea.bottom() + 1 - y - safeGap) : cellH;

        for (int c = 0; c < colsInRow && cursor < count; ++c) {
            const int x = workArea.x() + safeGap + c * (cellW + safeGap);
            const int w = (c == colsInRow - 1) ? qMax(cellW, workArea.right() + 1 - x - safeGap) : cellW;
            rects.append(QRect(x, y, qMax(1, w), qMax(1, h)));
            ++cursor;
        }
    }
    return rects;
}

QRect WindowTiler::primaryWorkAreaPixels()
{
#ifdef Q_OS_WIN
    RECT rc{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &rc, 0)) {
        return QRect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
    }
#endif
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        return screen->availableGeometry();
    }
    return QRect(0, 0, 1280, 720);
}

#ifdef Q_OS_WIN
namespace {
struct PidWindowMatch {
    DWORD pid = 0;
    HWND hwnd = nullptr;
    qint64 area = 0;
};

struct EnumPidContext {
    QList<DWORD> targetPids;
    QList<PidWindowMatch> bestMatches;
};

BOOL CALLBACK enumTopWindowProc(HWND hwnd, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<EnumPidContext*>(lParam);
    if (!ctx || !IsWindow(hwnd)) {
        return TRUE;
    }

    DWORD winPid = 0;
    GetWindowThreadProcessId(hwnd, &winPid);
    if (winPid == 0 || !ctx->targetPids.contains(winPid)) {
        return TRUE;
    }

    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) {
        return TRUE;
    }

    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) != 0) {
        return TRUE;
    }

    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) {
        return TRUE;
    }
    const qint64 w = qMax<qint64>(0, rc.right - rc.left);
    const qint64 h = qMax<qint64>(0, rc.bottom - rc.top);
    const qint64 area = w * h;

    for (PidWindowMatch& match : ctx->bestMatches) {
        if (match.pid == winPid) {
            if (!match.hwnd || area > match.area) {
                match.hwnd = hwnd;
                match.area = area;
            }
            break;
        }
    }
    return TRUE;
}

HWND findMainWindowForPid(qint64 pid)
{
    if (pid <= 0) {
        return nullptr;
    }
    EnumPidContext ctx;
    const DWORD dpid = static_cast<DWORD>(pid);
    ctx.targetPids.append(dpid);
    ctx.bestMatches.append({ dpid, nullptr, -1 });
    EnumWindows(enumTopWindowProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.bestMatches.first().hwnd;
}
}  // namespace
#endif

int WindowTiler::tileWindowsForPids(const QList<qint64>& pids, const QRect& workArea)
{
#ifdef Q_OS_WIN
    EnumPidContext ctx;
    for (const qint64 pid : pids) {
        if (pid <= 0) {
            continue;
        }
        const DWORD dpid = static_cast<DWORD>(pid);
        if (!ctx.targetPids.contains(dpid)) {
            ctx.targetPids.append(dpid);
            ctx.bestMatches.append({ dpid, nullptr, -1 });
        }
    }
    if (ctx.targetPids.isEmpty()) {
        return 0;
    }

    EnumWindows(enumTopWindowProc, reinterpret_cast<LPARAM>(&ctx));

    QList<HWND> matchedHwnds;
    for (const PidWindowMatch& m : ctx.bestMatches) {
        if (m.hwnd) {
            matchedHwnds.append(m.hwnd);
        }
    }
    if (matchedHwnds.isEmpty()) {
        return 0;
    }

    const QRect area = workArea.isValid() ? workArea : primaryWorkAreaPixels();
    const QList<QRect> rects = computeGridRects(area, static_cast<int>(matchedHwnds.size()));
    int positioned = 0;
    for (int i = 0; i < matchedHwnds.size() && i < rects.size(); ++i) {
        HWND hwnd = matchedHwnds.at(i);
        const QRect& r = rects.at(i);
        if (IsIconic(hwnd)) {
            ShowWindow(hwnd, SW_RESTORE);
        }
        if (SetWindowPos(hwnd, HWND_TOP, r.x(), r.y(), r.width(), r.height(), SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
            ++positioned;
        }
    }
    return positioned;
#else
    Q_UNUSED(pids);
    Q_UNUSED(workArea);
    return 0;
#endif
}

bool WindowTiler::focusWindowForPid(qint64 pid)
{
#ifdef Q_OS_WIN
    HWND hwnd = findMainWindowForPid(pid);
    if (!hwnd) {
        return false;
    }
    if (IsIconic(hwnd)) {
        ShowWindow(hwnd, SW_RESTORE);
    }
    BringWindowToTop(hwnd);
    return SetForegroundWindow(hwnd) != FALSE;
#else
    Q_UNUSED(pid);
    return false;
#endif
}

bool WindowTiler::hasWindowForPid(qint64 pid)
{
#ifdef Q_OS_WIN
    return findMainWindowForPid(pid) != nullptr;
#else
    Q_UNUSED(pid);
    return false;
#endif
}

qint64 WindowTiler::queryProcessMemoryBytes(qint64 pid)
{
#ifdef Q_OS_WIN
    if (pid <= 0) {
        return -1;
    }
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!proc) {
        return -1;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    qint64 workingSet = -1;
    if (K32GetProcessMemoryInfo(proc, &pmc, sizeof(pmc))) {
        workingSet = static_cast<qint64>(pmc.WorkingSetSize);
    }
    CloseHandle(proc);
    return workingSet;
#else
    Q_UNUSED(pid);
    return -1;
#endif
}
