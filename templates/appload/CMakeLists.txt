cmake_minimum_required(VERSION 3.16)
project(myapp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The backend, started by AppLoad as backend/entry
add_executable(entry backend/main.cpp)
target_include_directories(entry PRIVATE backend)
# The helpers' headers (appload.h, pen_strokes.h, http_share.h): the
# xochitl-helpers submodule
if(NOT EXISTS ${CMAKE_SOURCE_DIR}/xochitl-helpers/CMakeLists.txt)
    message(FATAL_ERROR "xochitl-helpers is missing: git submodule add https://github.com/cyprienruffino/xochitl-helpers.git (or git submodule update --init)")
endif()
add_subdirectory(xochitl-helpers)
target_link_libraries(entry PRIVATE XochitlHelpers::backend)

# The frontend, packed into resources.rcc
if(NOT RCC_EXECUTABLE AND DEFINED ENV{RCC_EXECUTABLE})
    set(RCC_EXECUTABLE $ENV{RCC_EXECUTABLE})
endif()
find_program(RCC_EXECUTABLE NAMES rcc REQUIRED)
file(GLOB_RECURSE QML_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/ui/* ${CMAKE_SOURCE_DIR}/xochitl-helpers/qml/*)
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/resources.rcc
    COMMAND ${RCC_EXECUTABLE} --binary -o ${CMAKE_BINARY_DIR}/resources.rcc ${CMAKE_SOURCE_DIR}/application.qrc
    DEPENDS ${CMAKE_SOURCE_DIR}/application.qrc ${QML_FILES}
)
add_custom_target(resources ALL DEPENDS ${CMAKE_BINARY_DIR}/resources.rcc)

# The AppLoad application directory: cmake --install <build> --prefix dist/myapp
install(TARGETS entry DESTINATION backend)
install(FILES manifest.json icon.png ${CMAKE_BINARY_DIR}/resources.rcc DESTINATION .)
