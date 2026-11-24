cmake_minimum_required(VERSION 3.23)

cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)

set(PRODUCT_NAME "EleriumUI")
project(${PRODUCT_NAME} VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Configure CommonLibSSE-NG path
if(NOT DEFINED COMMONLIB_SSE_FOLDER)
    if(DEFINED ENV{COMMONLIB_SSE_FOLDER})
        set(COMMONLIB_SSE_FOLDER "$ENV{COMMONLIB_SSE_FOLDER}")
    else()
        set(COMMONLIB_SSE_FOLDER "${CMAKE_CURRENT_SOURCE_DIR}/../donors/CommonLibSSE-NG-alandtse")
    endif()
endif()

set(SKSE_SUPPORT_XBYAK OFF CACHE BOOL "Disable Xbyak" FORCE)
set(ENABLE_SKYRIM_SE ON CACHE BOOL "Enable Skyrim SE (1.5.97)" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "Enable Skyrim AE" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "Enable Skyrim VR" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "Disable tests" FORCE)

find_package(spdlog CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(directxtk CONFIG REQUIRED)

add_subdirectory("${COMMONLIB_SSE_FOLDER}" ${CMAKE_CURRENT_BINARY_DIR}/_deps/clib-build)
get_target_property(COMMONLIB_SRC_DIR CommonLibSSE SOURCE_DIR)

include(${COMMONLIB_SRC_DIR}/cmake/CommonLibSSE.cmake)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS "include/*.h" "include/*.hpp")

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.rc.in
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
    @ONLY
)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/EleriumVersion.h
    @ONLY
)

add_commonlibsse_plugin(
    ${PROJECT_NAME}
    NAME "EleriumUI"
    AUTHOR "Elerium UI"
    VERSION ${PROJECT_VERSION}
    MINIMUM_SKSE_VERSION 0.0.0.0
    SOURCES
        ${SOURCES}
        ${HEADERS}
        ${CMAKE_CURRENT_BINARY_DIR}/version.rc
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_precompile_headers(${PROJECT_NAME} PRIVATE include/PCH.h)

target_compile_definitions(
    ${PROJECT_NAME}
    PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        IMGUI_DEFINE_MATH_OPERATORS
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

target_include_directories(
    ${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE
        spdlog::spdlog
        imgui::imgui
        nlohmann_json::nlohmann_json
        Microsoft::DirectXTK
        d3d11.lib
        dxgi.lib
        d3dcompiler.lib
        windowscodecs.lib
        ole32.lib
)

# ---------------------------------------------------------------------------
# Deployment (optional)
#   ELERIUM_DEPLOY_DIR            - target SKSE\Plugins folder; empty disables deploy.
#   ELERIUM_DEPLOY_OVERWRITE_INI  - OFF (default): EleriumUI.ini is copied only if missing.
# ---------------------------------------------------------------------------
if(DEFINED ENV{ELERIUM_DEPLOY_DIR})
    set(_elerium_default_deploy "$ENV{ELERIUM_DEPLOY_DIR}")
else()
    set(_elerium_default_deploy "")
endif()
set(ELERIUM_DEPLOY_DIR "${_elerium_default_deploy}" CACHE PATH "SKSE/Plugins folder to deploy EleriumUI.dll/ini into (empty = no deploy)")
option(ELERIUM_DEPLOY_OVERWRITE_INI "Overwrite an existing deployed EleriumUI.ini on every build" OFF)

if(ELERIUM_DEPLOY_DIR)
    set(_elerium_ini_src "${CMAKE_CURRENT_SOURCE_DIR}/config/EleriumUI.ini")
    set(_elerium_ini_dst "${ELERIUM_DEPLOY_DIR}/EleriumUI.ini")
    if(ELERIUM_DEPLOY_OVERWRITE_INI)
        set(_elerium_ini_cmd ${CMAKE_COMMAND} -E copy_if_different "${_elerium_ini_src}" "${_elerium_ini_dst}")
    else()
        set(_elerium_ini_cmd ${CMAKE_COMMAND} -DSRC=${_elerium_ini_src} -DDST=${_elerium_ini_dst}
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyIfMissing.cmake")
    endif()

    add_custom_command(
        TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ELERIUM_DEPLOY_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>" "${ELERIUM_DEPLOY_DIR}/$<TARGET_FILE_NAME:${PROJECT_NAME}>"
        COMMAND ${_elerium_ini_cmd}
        COMMENT "Deploying EleriumUI ${PROJECT_VERSION} to ${ELERIUM_DEPLOY_DIR}"
        VERBATIM
    )
    message(STATUS "EleriumUI: deploy -> ${ELERIUM_DEPLOY_DIR} (overwrite ini: ${ELERIUM_DEPLOY_OVERWRITE_INI})")
else()
    message(STATUS "EleriumUI: ELERIUM_DEPLOY_DIR not set, post-build deploy disabled")
endif()
