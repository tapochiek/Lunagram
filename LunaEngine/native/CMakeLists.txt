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
    include(CTest)
    if (BUILD_TESTING)
        find_package(Python3 3.11 EXACT REQUIRED COMPONENTS Interpreter)
        add_test(NAME lunaengine COMMAND ${CMAKE_COMMAND} -E env
            "LUNA_LIFECYCLE_HOST=$<TARGET_FILE:LunaLifecycle>"
            "${Python3_EXECUTABLE}" -I -m unittest discover -v
            -s "${CMAKE_CURRENT_SOURCE_DIR}/../tests")
    endif()
endif()
