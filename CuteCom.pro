#
# Copyright (c) 2026 riceplus <https://github.com/riceplus>
#
# This file is part of CuteComCN.
# Licensed under the GNU GPL version 3 (or any later version).
# See LICENSE for details.
#
# Minimal .pro file for lupdate/lrelease translation workflow.
#

TEMPLATE = app
TARGET = cutecom
QT += widgets serialport network
SOURCES += main.cpp mainwindow.cpp controlpanel.cpp devicecombo.cpp \
           serialdevicelistmodel.cpp settings.cpp statusbar.cpp \
           sessionmanager.cpp datadisplay.cpp datahighlighter.cpp \
           searchpanel.cpp timeview.cpp ctrlcharacterspopup.cpp \
           plugin.cpp pluginmanager.cpp macroplugin.cpp macrosettings.cpp \
           netproxyplugin.cpp netproxysettings.cpp counterplugin.cpp
FORMS += controlpanel.ui mainwindow.ui statusbar.ui sessionmanager.ui \
         searchpanel.ui macroplugin.ui macrosettings.ui netproxyplugin.ui \
         netproxysettings.ui counterplugin.ui
TRANSLATIONS += cutecom_zh_CN.ts
