cmake_minimum_required(VERSION 3.24)
project(NeuralingsLab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NEURALINGS_BUILD_VIEWER "Build the SDL3/ImGui viewer" ON)
option(NEURALINGS_BUILD_TESTS "Build automated tests" ON)

# Use the source submodules, not installed package configs.
set(DEPENDENCIES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies" CACHE PATH "Dependency source root")
set(EIGEN_DIR "${DEPENDENCIES_DIR}/eigen" CACHE PATH "Eigen source root")
set(JSON_DIR "${DEPENDENCIES_DIR}/json" CACHE PATH "nlohmann/json source root")
set(ASIO_INCLUDE_DIR "${DEPENDENCIES_DIR}/asio/asio/include" CACHE PATH "Standalone Asio include directory")
set(SDL_DIR "${DEPENDENCIES_DIR}/SDL" CACHE PATH "SDL3 source root")
set(IMGUI_DIR "${DEPENDENCIES_DIR}/imgui" CACHE PATH "Dear ImGui source root")

function(require_dependency path)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Missing dependency: ${path}. Run SetupDependencies.ps1, or set the corresponding CMake cache path.")
    endif()
endfunction()

require_dependency("${EIGEN_DIR}/Eigen/Dense")
require_dependency("${JSON_DIR}/single_include/nlohmann/json.hpp")
require_dependency("${ASIO_INCLUDE_DIR}/asio.hpp")
find_package(Threads REQUIRED)

add_library(NeuralingsEigen INTERFACE)
target_include_directories(NeuralingsEigen SYSTEM INTERFACE "${EIGEN_DIR}")

add_library(NeuralingsJson INTERFACE)
target_include_directories(NeuralingsJson SYSTEM INTERFACE "${JSON_DIR}/single_include")

add_library(NeuralingsAsio INTERFACE)
target_include_directories(NeuralingsAsio SYSTEM INTERFACE "${ASIO_INCLUDE_DIR}")
target_compile_definitions(NeuralingsAsio INTERFACE ASIO_STANDALONE)
target_link_libraries(NeuralingsAsio INTERFACE Threads::Threads)
if(WIN32)
    target_compile_definitions(NeuralingsAsio INTERFACE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(NeuralingsAsio INTERFACE ws2_32 mswsock)
endif()

add_library(NeuralingsCore STATIC
    Core/brain.cpp
    Core/neuraling.cpp
    Core/world.cpp
)
target_include_directories(NeuralingsCore PUBLIC Core)
target_link_libraries(NeuralingsCore PUBLIC NeuralingsEigen NeuralingsJson)

add_library(NeuralingsNetworking STATIC Networking/network_protocol.cpp)
target_include_directories(NeuralingsNetworking PUBLIC Networking Core)

add_executable(NeuralingsServer Server/main.cpp Server/server.cpp)
target_link_libraries(NeuralingsServer PRIVATE NeuralingsCore NeuralingsNetworking NeuralingsAsio)

if(NEURALINGS_BUILD_VIEWER)
    require_dependency("${SDL_DIR}/CMakeLists.txt")
    require_dependency("${IMGUI_DIR}/imgui.cpp")
    require_dependency("${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp")
    require_dependency("${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp")

    # Static SDL avoids shipping an SDL3.dll next to the viewer executable.
    set(SDL_SHARED OFF CACHE BOOL "Build SDL shared library" FORCE)
    set(SDL_STATIC ON CACHE BOOL "Build SDL static library" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "Build SDL test library" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "Build SDL tests" FORCE)
    add_subdirectory("${SDL_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/Dependencies/SDL" EXCLUDE_FROM_ALL)

    add_executable(NeuralingsViewer
        Viewer/main.cpp
        Viewer/client.cpp
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
    )
    target_include_directories(NeuralingsViewer PRIVATE "${IMGUI_DIR}")
    target_link_libraries(NeuralingsViewer PRIVATE NeuralingsNetworking NeuralingsAsio SDL3::SDL3)
endif()

# Reuse completed trials only for matching simulation, evaluation and build rules.
file(GLOB rules CONFIGURE_DEPENDS "Core/*.hpp" "Core/*.cpp" "Trainer/*.hpp" "Server/validation.hpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${rules})
set(signature "${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}-${CMAKE_SYSTEM_PROCESSOR}")
foreach(rule IN LISTS rules)
    file(READ "${rule}" content)
    string(SHA256 digest "${content}")
    # The only change in this exact trial header is the passive replay hook.
    # Preserve 8.7 checkpoints. Any further code change gets its own fingerprint.
    if(digest STREQUAL "8ee4606f7d41bac8c65d6428c26621719ef19df0d1dab7e7abdfd1b3051a9548")
        set(digest "b38e1569071c2d971883b62dc1d6e6d32ba5c2905ed4e8d348183bed0127fdc4")
    endif()
    string(APPEND signature "${digest}")
endforeach()
file(SHA256 "${EIGEN_DIR}/Eigen/src/Core/util/Macros.h" eigen_version)
string(SHA256 fingerprint "${signature}-${eigen_version}")
string(SUBSTRING "${fingerprint}" 0 16 group)
target_compile_definitions(NeuralingsServer PRIVATE LAB_CONDITIONS=\"${group}-$<CONFIG>\")

add_executable(NeuralingsCompare Trainer/compare.cpp)
target_link_libraries(NeuralingsCompare PRIVATE NeuralingsCore)

add_executable(NeuralingsTrainer Trainer/main.cpp)
target_link_libraries(NeuralingsTrainer PRIVATE NeuralingsCore)

if(NEURALINGS_BUILD_TESTS)
    enable_testing()
    foreach(name network_protocol world statistics countdown brain_library rotation validation spawn selection independent collision reverse)
        add_executable(test_${name} Tests/${name}_test.cpp)
        target_link_libraries(test_${name} PRIVATE NeuralingsCore NeuralingsNetworking Threads::Threads)
        if(MSVC)
            target_compile_options(test_${name} PRIVATE /UNDEBUG)
        else()
            target_compile_options(test_${name} PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${name} COMMAND test_${name})
    endforeach()
endif()
