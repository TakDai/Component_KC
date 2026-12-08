cmake_minimum_required(VERSION 3.19)
project(ComponentKC VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network Sql)

add_executable(ComponentKC WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/Catalog.h src/Catalog.cpp
    src/HttpLibServer.h src/HttpLibServer.cpp
    src/KicadConfig.h src/KicadConfig.cpp
    src/LibraryStore.h src/LibraryStore.cpp
    src/LibPickerDialog.h src/LibPickerDialog.cpp
    src/MainWindow.h src/MainWindow.cpp
)

target_link_libraries(ComponentKC PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Sql)

set_target_properties(ComponentKC PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Component KC"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.takdai.componentkc")

install(TARGETS ComponentKC BUNDLE DESTINATION . RUNTIME DESTINATION bin)
