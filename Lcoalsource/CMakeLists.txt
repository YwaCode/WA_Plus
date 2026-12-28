# Lcoalsource：ElaWidgetTools 组件库，编译为动态库供 application_code 调用
file(GLOB_RECURSE ELA_HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
file(GLOB_RECURSE ELA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

# 字体资源约 141MB：必须走 big resources（rcc 生成二进制目标文件），
# 否则 rcc 会生成上百 MB 的 qrc_*.cpp，MSVC 编译时报 “编译器的堆空间不足(C1060)”
qt6_add_big_resources(ELA_RES "${CMAKE_CURRENT_SOURCE_DIR}/Reasource/ElaWidgetTools.qrc")

add_library(ElaWidgetTools SHARED
    ${ELA_SOURCES}
    ${ELA_HEADERS}
    ${ELA_RES}
)

# 构建动态库时导出符号（ElaProperty.h 依据该宏切换 Q_DECL_EXPORT / Q_DECL_IMPORT）
target_compile_definitions(ElaWidgetTools PRIVATE ELAWIDGETTOOLS_LIBRARY)

# 公开头文件目录，主程序包含 "ElaWindow.h" 等即可直接编译
target_include_directories(ElaWidgetTools PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/ApplicationComponents"
    "${CMAKE_CURRENT_SOURCE_DIR}/DeveloperComponents"
    "${CMAKE_CURRENT_SOURCE_DIR}/private"
)

target_link_libraries(ElaWidgetTools PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

# ElaTabBar.cpp 使用了 Qt 私有头 "private/qtabbar_p.h"，需要 Widgets 私有模块提供的私有头目录
target_link_libraries(ElaWidgetTools PRIVATE Qt6::WidgetsPrivate)

# DWM 毛玻璃 / Mica 与 DXGI 截屏相关系统库
if(WIN32)
    target_link_libraries(ElaWidgetTools PRIVATE dwmapi d3d11 dxgi)
endif()

set_target_properties(ElaWidgetTools PROPERTIES
    OUTPUT_NAME "ElaWidgetTools"
)
