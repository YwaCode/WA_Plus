cmake_minimum_required(VERSION 3.21)

# 安卓端工程（WA+ Mobile）：独立于 Windows_App 的 CMake 工程，
# 通过显式引用 Windows_App/Function 的跨平台业务类实现代码复用。
project(WA_Mobile VERSION 1.0.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

# ---------------------------------------------------------------- Qt6（安卓套件）
# 默认使用本机 Qt for Android 套件（arm64-v8a），可用 -DQT_ROOT=... 覆盖
if(NOT DEFINED QT_ROOT OR QT_ROOT STREQUAL "")
    if(DEFINED ENV{QTDIR})
        set(QT_ROOT "$ENV{QTDIR}")
    else()
        set(QT_ROOT "D:/FuckingApp/Qt/6.8.3/android_arm64_v8a")
    endif()
endif()
set(QT_ROOT "${QT_ROOT}" CACHE PATH "Qt6 安装目录（安卓套件，含 bin/lib 的目录）")
list(APPEND CMAKE_PREFIX_PATH "${QT_ROOT}")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Bluetooth QuickDialogs2)

qt_standard_project_setup(REQUIRES 6.5)

# ---------------------------------------------------------------- 共享业务层
# 显式列出 Windows_App/Function 中的跨平台子集（不使用 GLOB，避免把桌面专属类带进来）。
# 注意：Ywa_UdpManager.cpp 通过 Ywa_CameraStreamManager.h 用到 YwaMedia 内联函数与 QtMultimedia 头。
set(YWA_SHARED_FUNCTION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Windows_App/Function")

set(YWA_SHARED_FUNCTION_SOURCES
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_TcpClientManager.cpp"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_TcpClientManager.h"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_TcpServerManager.cpp"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_TcpServerManager.h"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_UdpManager.cpp"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_UdpManager.h"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_DebugDataEngine.cpp"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_DebugDataEngine.h"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_BluetoothManager.cpp"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_BluetoothManager.h"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_UpdateManager.cpp"
    "${YWA_SHARED_FUNCTION_DIR}/Ywa_UpdateManager.h"
)

# ---------------------------------------------------------------- 主程序
qt_add_executable(WA_Mobile
    src/main.cpp

    src/bridge/Ywa_MobileComm.h
    src/bridge/Ywa_MobileComm.cpp
    src/bridge/Ywa_MobileDebug.h
    src/bridge/Ywa_MobileDebug.cpp
    src/bridge/Ywa_MobileSettings.h
    src/bridge/Ywa_MobileSettings.cpp
    src/bridge/Ywa_MobileAccount.h
    src/bridge/Ywa_MobileAccount.cpp
    src/bridge/Ywa_MobileSystem.h
    src/bridge/Ywa_MobileSystem.cpp
    src/bridge/Ywa_MobileMedia.h
    src/bridge/Ywa_MobileMedia.cpp

    resources.qrc

    ${YWA_SHARED_FUNCTION_SOURCES}
)

target_include_directories(WA_Mobile PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/bridge"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/items"
    "${YWA_SHARED_FUNCTION_DIR}"
    # 共享头 Ywa_CameraStreamManager.h 声明了 QAudioFormat 类型；安卓端不实例化音视频采集，
    # 仅需头文件路径，不链接 Qt6::Multimedia，避免把摄像头/传感器相关 Java 类打进 APK。
    "${QT_ROOT}/include/QtMultimedia"
)

# 应用内展示版本号与 CMake 工程版本保持同一来源，避免「关于」显示与实际安装包版本不一致
target_compile_definitions(WA_Mobile PRIVATE YWA_APP_VERSION="${PROJECT_VERSION}")

target_link_libraries(WA_Mobile PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Bluetooth
)

# ---------------------------------------------------------------- QML 模块
# 页面 QML 与波形控件（QML_NAMED_ELEMENT(WaveformItem)）统一注册到 WaMobile 模块：
# - QML_FILES 的资源别名设为文件名，统一落在模块根目录，同模块组件与 C++ 类型可直接互相引用；
# - main.cpp 通过 engine.loadFromModule("WaMobile", "Main") 加载；
# - 图标资源仍由 resources.qrc 提供（qrc:/icons/...）。
set(YWA_QML_FILES
    Theme.qml
    AppIcon.qml
    ElaButton.qml
    ElaTextField.qml
    ElaSwitch.qml
    HoldButton.qml
    IconButton.qml
    PillChip.qml
    BottomSheet.qml
    ManualCodeBlock.qml
    CommConfigPanel.qml
    GamepadPad.qml
    PrivacyDialog.qml
    Main.qml
    CommPage.qml
    DebugPage.qml
    SettingsPage.qml
)
foreach(_ywa_qml IN LISTS YWA_QML_FILES)
    set_source_files_properties("src/qml/${_ywa_qml}" PROPERTIES QT_RESOURCE_ALIAS "${_ywa_qml}")
endforeach()
list(TRANSFORM YWA_QML_FILES PREPEND "src/qml/")

qt_add_qml_module(WA_Mobile
    URI WaMobile
    VERSION 1.0
    QML_FILES
        ${YWA_QML_FILES}
    SOURCES
        src/items/Ywa_MobileWaveformItem.h
        src/items/Ywa_MobileWaveformItem.cpp
        src/items/Ywa_MobileVideoItem.h
        src/items/Ywa_MobileVideoItem.cpp
)

# ---------------------------------------------------------------- 安卓打包配置
# 目标 SDK 版本与本机 Android SDK 已安装的 platforms/android-35 对齐，避免 Gradle 找不到对应平台
# versionCode 必须是正整数且每次上架递增；versionName 为应用商店展示给用户的版本字符串
set(QT_ANDROID_VERSION_CODE "6" CACHE STRING "Android versionCode（每次发布递增的整数）")
set(QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}" CACHE STRING "Android versionName（展示用版本名）")
set_target_properties(WA_Mobile PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
    QT_ANDROID_PACKAGE_NAME "com.ywacode.waplus"
    QT_ANDROID_MIN_SDK_VERSION 26
    QT_ANDROID_TARGET_SDK_VERSION 35
    QT_ANDROID_VERSION_CODE "${QT_ANDROID_VERSION_CODE}"
    QT_ANDROID_VERSION_NAME "${QT_ANDROID_VERSION_NAME}"
)
