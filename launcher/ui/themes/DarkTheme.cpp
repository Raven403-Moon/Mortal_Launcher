// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2024 Tayou <git@tayou.org>
 *  Copyright (C) 2024 TheKodeToad <TheKodeToad@proton.me>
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
#include "DarkTheme.h"

#include <QObject>

QString DarkTheme::id()
{
    return "dark";
}

QString DarkTheme::name()
{
    return QObject::tr("Dark (Mortal Navy)");
}

QPalette DarkTheme::colorScheme()
{
    QPalette darkPalette;
    darkPalette.setColor(QPalette::Window, QColor(15, 23, 42));
    darkPalette.setColor(QPalette::WindowText, QColor(241, 245, 249));
    darkPalette.setColor(QPalette::Base, QColor(10, 16, 30));
    darkPalette.setColor(QPalette::AlternateBase, QColor(20, 30, 50));
    darkPalette.setColor(QPalette::ToolTipBase, QColor(15, 23, 42));
    darkPalette.setColor(QPalette::ToolTipText, QColor(226, 232, 240));
    darkPalette.setColor(QPalette::Text, QColor(241, 245, 249));
    darkPalette.setColor(QPalette::Button, QColor(24, 36, 60));
    darkPalette.setColor(QPalette::ButtonText, QColor(241, 245, 249));
    darkPalette.setColor(QPalette::BrightText, QColor(56, 189, 248));
    darkPalette.setColor(QPalette::Link, QColor(56, 189, 248));
    darkPalette.setColor(QPalette::Highlight, QColor(14, 165, 233));
    darkPalette.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    darkPalette.setColor(QPalette::PlaceholderText, QColor(100, 116, 139));
    return fadeInactive(darkPalette, fadeAmount(), fadeColor());
}

double DarkTheme::fadeAmount()
{
    return 0.5;
}

QColor DarkTheme::fadeColor()
{
    return QColor(15, 23, 42);
}

bool DarkTheme::hasStyleSheet()
{
    return true;
}

QString DarkTheme::appStyleSheet()
{
    return QStringLiteral(
        "QToolTip { color: #e2e8f0; background-color: #0f172a; border: 1px solid #38bdf8; padding: 3px 6px; }"
        "QToolBar { background-color: #111c32; border-bottom: 1px solid #1e293b; spacing: 3px; }"
        "QToolBar#instanceToolBar { border-left: 1px solid #1e293b; border-bottom: none; }"
        "QToolButton { border-radius: 4px; padding: 3px 6px; }"
        "QToolButton:hover { background-color: rgba(56, 189, 248, 0.16); border: 1px solid rgba(56, 189, 248, 0.35); }"
        "QToolButton:pressed, QToolButton:checked { background-color: rgba(14, 165, 233, 0.28); border: 1px solid #38bdf8; }"
        "QStatusBar { background-color: #0b1222; border-top: 1px solid #1e293b; color: #94a3b8; }"
        "QPushButton { border: 1px solid #334155; border-radius: 4px; padding: 4px 10px; background-color: #18243c; }"
        "QPushButton:hover { border-color: #38bdf8; background-color: #1e2f4f; }"
        "QPushButton:pressed { background-color: #0284c7; border-color: #7dd3fc; }"
        "QTabBar::tab { background: #141e32; border: 1px solid #1e293b; border-radius: 4px; padding: 4px 10px; margin-right: 3px; }"
        "QTabBar::tab:selected { background: #0f2942; border-color: #38bdf8; color: #f8fafc; }"
        "QTabBar::tab:hover:!selected { background: #1a2944; }");
}

QString DarkTheme::tooltip()
{
    return "";
}
