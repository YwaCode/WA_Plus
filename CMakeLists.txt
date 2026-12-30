cmake_minimum_required(VERSION 3.21)

# 顶层工程：统一管理 Lcoalsource（动态库）与 Windows_App（可执行程序）
project(WA+ VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Qt 元对象 / 资源 / 界面文件自动化处理
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# 源码统一为 UTF-8 编码，避免 MSVC 按本地代码页解析中文
if(MSVC)
    add_compile_options(/utf-8)
endif()

# ---------------------------------------------------------------- 输出目录
# 所有可执行程序统一输出到工程根目录的 bin，动态库同样输出到 bin（运行期可直接加载）
set(YWA_BIN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(YWA_LIB_DIR "${CMAKE_CURRENT_BINARY_DIR}/lib")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${YWA_BIN_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${YWA_LIB_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${YWA_LIB_DIR}")

# 多配置生成器（Visual Studio）默认追加 Debug/Release 子目录，这里统一抹平
foreach(_ywa_cfg IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${_ywa_cfg}" _YWA_CFG)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_YWA_CFG} "${YWA_BIN_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${_YWA_CFG} "${YWA_LIB_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${_YWA_CFG} "${YWA_LIB_DIR}")
endforeach()

# ---------------------------------------------------------------- Qt6
# Qt 安装路径：优先使用 -DQT_ROOT=... 或环境变量 QTDIR，否则取本机默认路径
if(NOT DEFINED QT_ROOT OR QT_ROOT STREQUAL "")
    if(DEFINED ENV{QTDIR})
        set(QT_ROOT "$ENV{QTDIR}")
    else()
        set(QT_ROOT "D:/FuckingApp/Qt/6.8.3/msvc2022_64")
    endif()
endif()
set(QT_ROOT "${QT_ROOT}" CACHE PATH "Qt6 安装目录（含 bin/lib 的 msvc 套件目录）")

if(NOT TARGET Qt6::Core)
    list(APPEND CMAKE_PREFIX_PATH "${QT_ROOT}")
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets SerialPort Network Multimedia Bluetooth)
endif()

# Qt WebEngine 为可选组件：安装后 3D 姿态视图自动启用（未安装时 3D 控件显示占位提示）
find_package(Qt6 6.5 QUIET COMPONENTS WebEngineWidgets)

# 视觉识别推理引擎（YOLO 模型库）后续接入：原 OpenCV 依赖已移除

message(STATUS "Qt6 套件目录 : ${QT_ROOT}")
message(STATUS "可执行输出   : ${YWA_BIN_DIR}")

# ---------------------------------------------------------------- 子工程
add_subdirectory(Lcoalsource)      # 生成 ElaWidgetTools 动态库
add_subdirectory(Windows_App) # 生成主程序 exe（输出到 bin）

# ---------------------------------------------------------------- WebEngine 兜底
# 防止 Windows_App/CMakeLists.txt 中的 WebEngine 配置被覆盖丢失，这里检测并补齐
set(_ywa_app_target "")
if(TARGET "WA+")
    set(_ywa_app_target "WA+")
endif()
if(_ywa_app_target)
    target_compile_definitions(${_ywa_app_target} PRIVATE YWA_APP_VERSION="${PROJECT_VERSION}")
    if(TARGET Qt6::WebEngineWidgets)
        get_target_property(_ywa_link_libs ${_ywa_app_target} LINK_LIBRARIES)
        if(NOT "Qt6::WebEngineWidgets" IN_LIST _ywa_link_libs)
            target_link_libraries(${_ywa_app_target} PUBLIC Qt6::WebEngineWidgets)
            target_compile_definitions(${_ywa_app_target} PRIVATE YWA_HAS_WEBENGINE=1)
            message(STATUS "已为 ${_ywa_app_target} 自动补齐 Qt WebEngine 链接（YWA_HAS_WEBENGINE=1）")
        endif()
    else()
        message(STATUS "未找到 Qt6::WebEngineWidgets：请确认 Qt 6.8.3 已安装 Qt WebEngine 及其依赖 Qt WebChannel、Qt Positioning")
    endif()
endif()

# ---------------------------------------------------------------- Three.js 资源
# 配置阶段直接把 Resource/3d 下的 three.min.js、OBJLoader.js、GLTFLoader.js 复制到 bin/3d
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/Windows_App/Resource/3d/"
     DESTINATION "${YWA_BIN_DIR}/3d")

# YOLO 训练 / 推理 Python 驱动脚本，配置阶段复制到 bin/yolo
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/Windows_App/Resource/yolo/"
     DESTINATION "${YWA_BIN_DIR}/yolo")


