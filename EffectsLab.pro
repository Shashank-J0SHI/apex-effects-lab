# Effects Lab: runs the lighting effects on simulated LEDs, and on the SAL-061 bars when asked.
# src/BarOutput.cpp is the only file that may reach hardware. Keep libusb, i2c and
# OpenRGB's Controllers/ out of this project.

TEMPLATE = app
TARGET   = EffectsLab
QT      += core gui widgets opengl openglwidgets
CONFIG  += c++17 release silent precompile_header
CONFIG  -= debug debug_and_release

PRECOMPILED_HEADER = src/pch.h

DESTDIR     = build
OBJECTS_DIR = build/obj
MOC_DIR     = build/moc
RCC_DIR     = build/rcc
UI_DIR      = build/ui

DEFINES += WIN32 _MBCS WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES
QMAKE_CFLAGS   += /MP8
QMAKE_CXXFLAGS += /MP8 /utf-8
LIBS += -lole32 -lopengl32 -luser32 -lgdi32 -lhid -lsetupapi -ld3d11 -ldxgi

QCE = third_party/QCodeEditor
LUA = third_party/lua/lua-5.4.8/src

INCLUDEPATH += \
    src src/compat src/effects openrgb \
    effects effects/Effects effects/Audio \
    effects/ScreenCapturer effects/ScreenCapturer/qt effects/ScreenCapturer/windows \
    effects/Dependencies/chuck_fft effects/Dependencies/ctkrangeslider \
    $$QCE/include $$QCE/include/internal third_party/SimplexNoise/src $$LUA

HEADERS += $$files(src/*.h, true) $$files(effects/*.h, true) $$files($$QCE/include/*.hpp, true)
FORMS   += $$files(effects/*.ui, true)
SOURCES += \
    $$files(src/*.cpp, true) \
    $$files(effects/*.cpp, true) \
    $$files($$QCE/src/*.cpp, true) \
    effects/Dependencies/chuck_fft/chuck_fft.c \
    third_party/SimplexNoise/src/SimplexNoise.cpp \
    openrgb/hsv.cpp \
    $$files($$LUA/*.c)
# Leave out the standalone tools and the modules that open files or load DLLs.
SOURCES -= $$LUA/lua.c $$LUA/luac.c $$LUA/linit.c $$LUA/loadlib.c $$LUA/liolib.c $$LUA/loslib.c

RESOURCES += effects/resources.qrc $$QCE/resources/qcodeeditor_resources.qrc
