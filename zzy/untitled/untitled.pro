#-------------------------------------------------
# 修复后的移植项目.pro文件（适配Qt5 + MinGW 32位 + OpenCV3.4）
#-------------------------------------------------

QT       += core gui network sql

# Qt5必须的widgets模块
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

# 补充用到的模块（根据代码功能确认）
QT += printsupport multimedia

# 项目名称
TARGET = face_recognition_system
TEMPLATE = app

# C++11标准（匹配OpenCV3.4）
CONFIG += c++11
QMAKE_CXXFLAGS += -std=c++11

# 禁用Qt废弃API警告（可选，减少编译提示）
DEFINES += QT_DEPRECATED_WARNINGS

# ===================== 源文件/头文件/UI文件 =====================
SOURCES += \
        controlcwidget.cpp \
        databasemanger.cpp \
        facerecognitionworker.cpp \
        facerecognizerwidget.cpp \
        globalval.cpp \
        historyrecordwidget.cpp \
        main.cpp \
        mqtthandler.cpp \
        qcustomplot.cpp \
        recognizer.cpp \
        showdate.cpp \
        widget.cpp

HEADERS += \
        controlcwidget.h \
        databasemanger.h \
        facerecognitionworker.h \
        facerecognizerwidget.h \
        globalval.h \
        historyrecordwidget.h \
        mqtthandler.h \
        qcustomplot.h \
        recognizer.h \
        resourcedefines.h \
        showdate.h \
        widget.h

FORMS += \
        controlcwidget.ui \
        facerecognizerwidget.ui \
        historyrecordwidget.ui \
        showdate.ui \
        widget.ui

RESOURCES += \
    pic.qrc

# ===================== MQTT库配置（修复） =====================
# 区分debug/release版本
win32:CONFIG(release, debug|release): LIBS += -L$$PWD/lib/ -lQt5Qmqtt
else:win32:CONFIG(debug, debug|release): LIBS += -L$$PWD/lib/ -lQt5Qmqttd
# MQTT头文件路径（确保$$PWD/mqtt目录存在）
INCLUDEPATH += $$PWD/mqtt
DEPENDPATH += $$PWD/mqtt

# ===================== OpenCV库配置（核心修复） =====================
# 1. OpenCV头文件路径（请确认你的实际路径，建议改成相对路径）
OPENCV_PATH = E:/OPENCV/opencv3.4-install/install
INCLUDEPATH += $$OPENCV_PATH/include
INCLUDEPATH += $$OPENCV_PATH/include/opencv
INCLUDEPATH += $$OPENCV_PATH/include/opencv2

# 2. OpenCV库路径（逐个链接核心库，避免通配符）
# 只链接常用核心库，减少编译体积（根据你的代码功能增减）
LIBS += -L$$OPENCV_PATH/x86/mingw/lib/ \
        -lopencv_core340 \
        -lopencv_imgproc340 \
        -lopencv_highgui340 \
        -lopencv_imgcodecs340 \
        -lopencv_objdetect340 \
        -lopencv_videoio340 \
        -lopencv_features2d340 \
        -lopencv_calib3d340

# ===================== 通用配置 =====================
INCLUDEPATH += $$PWD/.
DEPENDPATH += $$PWD/.

# 可执行文件输出路径（方便查找）
DESTDIR = $$PWD/bin
OBJECTS_DIR = $$PWD/obj
MOC_DIR = $$PWD/moc
RCC_DIR = $$PWD/rcc

# 部署规则（默认）
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
