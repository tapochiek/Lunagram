cmake_minimum_required(VERSION 3.16)
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(LunagramLifecycle LANGUAGES CXX)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)
add_executable(LunaLifecycle main.cpp lifecycle.cpp lifecycle.h)
set_target_properties(LunaLifecycle PROPERTIES AUTOMOC ON)
target_compile_features(LunaLifecycle PRIVATE cxx_std_17)
target_link_libraries(LunaLifecycle PRIVATE Qt6::Core)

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
