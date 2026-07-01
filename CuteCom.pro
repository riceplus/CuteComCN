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
