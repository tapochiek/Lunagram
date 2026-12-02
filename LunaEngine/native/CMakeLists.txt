cmake_minimum_required(VERSION 3.16)
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(LunagramLifecycle LANGUAGES CXX)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)
add_library(luna_runtime STATIC lifecycle.cpp lifecycle.h preview.cpp preview.h)
set_target_properties(luna_runtime PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_compile_features(luna_runtime PUBLIC cxx_std_17)
target_include_directories(luna_runtime PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(luna_runtime PUBLIC Qt6::Core)

if (LUNAGRAM_BUILD_LIFECYCLE_HOST OR CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(LunaLifecycle main.cpp)
    target_link_libraries(LunaLifecycle PRIVATE luna_runtime)
endif()

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    add_library(luna_workbench STATIC workbench.cpp workbench.h)
    target_link_libraries(luna_workbench PUBLIC luna_runtime Qt6::Widgets)
    qt_add_resources(luna_workbench example_plugin PREFIX "/examples"
        BASE "../tests/fixtures" FILES "../tests/fixtures/hello_world.plugin")
    qt_add_executable(LunagramPluginWorkbench workbench_main.cpp)
    set_target_properties(LunagramPluginWorkbench PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(LunagramPluginWorkbench PRIVATE luna_workbench)
    include(CTest)
    if (BUILD_TESTING)
        find_package(Python3 3.11 EXACT REQUIRED COMPONENTS Interpreter)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        add_executable(luna_workbench_test workbench_test.cpp)
        set_target_properties(luna_workbench_test PROPERTIES AUTOMOC ON)
        target_link_libraries(luna_workbench_test PRIVATE luna_workbench Qt6::Test)
        add_test(NAME workbench COMMAND luna_workbench_test)
        set_tests_properties(workbench PROPERTIES TIMEOUT 45 ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;LUNA_TEST_PYTHON=${Python3_EXECUTABLE}")
        add_test(NAME lunaengine COMMAND ${CMAKE_COMMAND} -E env
            "LUNA_LIFECYCLE_HOST=$<TARGET_FILE:LunaLifecycle>"
            "${Python3_EXECUTABLE}" -I -m unittest discover -v
            -s "${CMAKE_CURRENT_SOURCE_DIR}/../tests")
    endif()
endif()
