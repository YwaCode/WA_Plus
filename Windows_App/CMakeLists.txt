cmake_minimum_required(VERSION 3.5)
project(WA+ LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)


file(GLOB SRC 
    ${PROJECT_SOURCE_DIR}/*.cpp
    ${PROJECT_SOURCE_DIR}/*.h 

    ${PROJECT_SOURCE_DIR}/Page/*.cpp
    ${PROJECT_SOURCE_DIR}/Page/*.h

    ${PROJECT_SOURCE_DIR}/Function/*.cpp
    ${PROJECT_SOURCE_DIR}/Function/*.h
   
    ${PROJECT_SOURCE_DIR}/*.rc
)

qt6_add_big_resources(RES YwaResource.qrc) 

add_executable(${PROJECT_NAME} ${SRC} ${RES})

target_include_directories(${PROJECT_NAME}
    PUBLIC
        ${PROJECT_SOURCE_DIR}/Page
        ${PROJECT_SOURCE_DIR}/Function
        ${PROJECT_SOURCE_DIR}
)

set_target_properties(${PROJECT_NAME}
    PROPERTIES
        WIN32_EXECUTABLE True  
        RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/../bin

)


target_link_libraries(${PROJECT_NAME}
    PUBLIC 
        Qt::Core
        Qt::Gui
        Qt::Widgets    
        Qt6::SerialPort
        Qt6::Network
        Qt6::Multimedia
        Qt6::Bluetooth
       

        ElaWidgetTools
)


