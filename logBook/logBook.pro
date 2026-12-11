QT += widgets network

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

TEMPLATE = app
TARGET = logBook

# 可执行文件图标（同时内嵌 DPI 感知清单）
RC_FILE = logBook.rc

# 窗口/任务栏图标
RESOURCES += logBook.qrc

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    datastore.cpp \
    holidayservice.cpp \
    calendargridwidget.cpp \
    daydetailpanel.cpp \
    summarypanel.cpp

HEADERS += \
    mainwindow.h \
    datastore.h \
    holidayservice.h \
    calendargridwidget.h \
    daydetailpanel.h \
    summarypanel.h

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
