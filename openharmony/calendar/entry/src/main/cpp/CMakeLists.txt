# Copyright (C) 2018 by Sascha Willems - www.saschawillems.de
#
# Copyright (C) 2026 by luzehui
#
# This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)

cmake_minimum_required(VERSION 3.10 FATAL_ERROR)

set(NAME calendar)

project(${NAME})

set(SRC_DIR ../../../../../../examples/${NAME})
set(BASE_DIR ../../../../../../base)
set(EXTERNAL_DIR ../../../../../../external)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_definitions(-DVK_USE_PLATFORM_OHOS)

file(GLOB EXAMPLE_SRC "${SRC_DIR}/*.cpp")

add_library(${NAME} SHARED ${EXAMPLE_SRC})

add_subdirectory(../../../../../base ${CMAKE_CURRENT_BINARY_DIR}/base)

include_directories(${BASE_DIR})
include_directories(${EXTERNAL_DIR}/glm)
include_directories(${EXTERNAL_DIR}/imgui)
include_directories(${EXTERNAL_DIR}/tinygltf)

target_link_libraries(${NAME} PUBLIC
    libbase
    uv
    ace_napi.z
    rawfile.z
    ace_ndk.z
    hilog_ndk.z
    vulkan
    libnative_window.so)
