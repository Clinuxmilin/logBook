QT += widgets network sql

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

# Release 构建后自动更新便携版：拷贝 exe 到 dist\LogBook 并补全 Qt 依赖
win32:CONFIG(release, debug|release) {
    DIST_DIR = $$PWD/dist/LogBook
    DIST_DIR_NATIVE = $$shell_path($$DIST_DIR)
    DIST_EXE = $$shell_path($$DIST_DIR/$${TARGET}.exe)
    WINDEPLOYQT = $$[QT_INSTALL_PREFIX]/bin/windeployqt.exe

    exists($$WINDEPLOYQT) {
        QMAKE_POST_LINK += $$QMAKE_CHK_DIR_EXISTS $$shell_quote($$DIST_DIR_NATIVE) $$QMAKE_MKDIR $$shell_quote($$DIST_DIR_NATIVE) $$escape_expand(\\n\\t)
        QMAKE_POST_LINK += $$QMAKE_COPY $$shell_quote($(DESTDIR_TARGET)) $$shell_quote($$DIST_EXE) $$escape_expand(\\n\\t)
        QMAKE_POST_LINK += $$shell_quote($$shell_path($$WINDEPLOYQT)) --release --no-opengl-sw --no-system-d3d-compiler $$shell_quote($$DIST_EXE) $$escape_expand(\\n\\t)
    }
}
