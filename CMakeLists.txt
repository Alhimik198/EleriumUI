cmake_minimum_required(VERSION 3.23)

cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)

set(PRODUCT_NAME "EleriumUI")
project(${PRODUCT_NAME} VERSION 0.7.0 LANGUAGES CXX)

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

# nifly (ousnius, GPL-3.0): reads the item models for the own icon renderer
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/extern/nifly" ${CMAKE_CURRENT_BINARY_DIR}/_deps/nifly-build EXCLUDE_FROM_ALL)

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

# the names of the presets, skins and layouts in data/: the player's own files are told from them (UserFiles)
set(ELERIUM_SHIPPED "")
foreach(_dir Presets Skins MenuSkins InventoryLayouts)
    file(GLOB _files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/SKSE/Plugins/EleriumUI/${_dir}/*.json")
    foreach(_f ${_files})
        get_filename_component(_n "${_f}" NAME_WLE)
        string(APPEND ELERIUM_SHIPPED "\t\t\"${_dir}/${_n}\",\n")
    endforeach()
endforeach()
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ShippedFiles.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/ShippedFiles.h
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
# the SKSE Menu Framework page: its header brings an ImGui of its own, kept apart from ours
set_source_files_properties(src/UI/SmfPage.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/extern/SKSEMenuFramework")

target_compile_definitions(
    ${PROJECT_NAME}
    PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        IMGUI_DEFINE_MATH_OPERATORS
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
    # a PDB beside the build (not deployed) so a crash log's EleriumUI.dll+offset can be read;
    # the optimised code stays as it was (/OPT:REF /OPT:ICF as without /DEBUG)
    target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:/Zi>)
    target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
endif()

target_include_directories(
    ${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

# Dear ImGui's core from extern/imgui (1.93.0, the same as vcpkg's: headers and backends still come from there), with
# the marks its tests use, for UiItems.cpp. Before imgui::imgui, so that its own core is not taken.
add_library(elerium_imgui STATIC
    extern/imgui/imgui.cpp extern/imgui/imgui_draw.cpp extern/imgui/imgui_tables.cpp extern/imgui/imgui_widgets.cpp)
target_compile_definitions(elerium_imgui PRIVATE IMGUI_ENABLE_TEST_ENGINE)
target_include_directories(elerium_imgui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/extern/imgui $<TARGET_PROPERTY:imgui::imgui,INTERFACE_INCLUDE_DIRECTORIES>)
find_path(ELERIUM_IMGUI_H imgui.h REQUIRED)
file(STRINGS ${ELERIUM_IMGUI_H}/imgui.h _imgui_have REGEX "define IMGUI_VERSION +\"")
string(REGEX MATCH "[0-9]+\\.[0-9.]+[0-9]" _imgui_have "${_imgui_have}")
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/extern/imgui/imgui.cpp _imgui_core LIMIT_COUNT 1)
if(NOT _imgui_have OR NOT _imgui_core MATCHES "v${_imgui_have}")
    message(FATAL_ERROR "extern/imgui is '${_imgui_core}', the installed imgui is '${_imgui_have}': they must be the same version")
endif()

target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE
        elerium_imgui
        spdlog::spdlog
        imgui::imgui
        nlohmann_json::nlohmann_json
        Microsoft::DirectXTK
        nifly
        d3d11.lib
        dxgi.lib
        d3dcompiler.lib
        windowscodecs.lib
        ole32.lib
)

# ---------------------------------------------------------------------------
# Deployment (optional). One DLL runs on both SE 1.5.97 and AE, so it can be
# deployed into two game builds at once.
#   ELERIUM_DEPLOY_DIR            - SKSE\Plugins folder (SE build); empty = none.
#   ELERIUM_DEPLOY_DIR_AE         - second SKSE\Plugins folder (AE build); empty = none.
#   ELERIUM_DEPLOY_OVERWRITE_INI  - OFF (default): EleriumUI.ini is copied only if missing.
# ---------------------------------------------------------------------------
if(DEFINED ENV{ELERIUM_DEPLOY_DIR})
    set(_elerium_default_deploy "$ENV{ELERIUM_DEPLOY_DIR}")
else()
    set(_elerium_default_deploy "")
endif()
if(DEFINED ENV{ELERIUM_DEPLOY_DIR_AE})
    set(_elerium_default_deploy_ae "$ENV{ELERIUM_DEPLOY_DIR_AE}")
else()
    set(_elerium_default_deploy_ae "")
endif()
set(ELERIUM_DEPLOY_DIR "${_elerium_default_deploy}" CACHE PATH "SKSE/Plugins folder to deploy EleriumUI.dll/ini into (empty = no deploy)")
set(ELERIUM_DEPLOY_DIR_AE "${_elerium_default_deploy_ae}" CACHE PATH "Second SKSE/Plugins folder (AE build) to deploy into (empty = none)")
option(ELERIUM_DEPLOY_OVERWRITE_INI "Overwrite an existing deployed EleriumUI.ini on every build" OFF)

set(_elerium_deploy_dirs "")
if(ELERIUM_DEPLOY_DIR)
    list(APPEND _elerium_deploy_dirs "${ELERIUM_DEPLOY_DIR}")
endif()
if(ELERIUM_DEPLOY_DIR_AE)
    list(APPEND _elerium_deploy_dirs "${ELERIUM_DEPLOY_DIR_AE}")
endif()
list(REMOVE_DUPLICATES _elerium_deploy_dirs)

set(_elerium_ini_src "${CMAKE_CURRENT_SOURCE_DIR}/config/EleriumUI.ini")
foreach(_deploy_dir IN LISTS _elerium_deploy_dirs)
    set(_elerium_ini_dst "${_deploy_dir}/EleriumUI.ini")
    if(ELERIUM_DEPLOY_OVERWRITE_INI)
        set(_elerium_ini_cmd ${CMAKE_COMMAND} -E copy_if_different "${_elerium_ini_src}" "${_elerium_ini_dst}")
    else()
        set(_elerium_ini_cmd ${CMAKE_COMMAND} -DSRC=${_elerium_ini_src} -DDST=${_elerium_ini_dst}
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyIfMissing.cmake")
    endif()

    add_custom_command(
        TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_deploy_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>" "${_deploy_dir}/$<TARGET_FILE_NAME:${PROJECT_NAME}>"
        COMMAND ${_elerium_ini_cmd}
        # the mod's data (icons, textures, skins, presets, icon packs) lives in the repository under data/
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/SKSE/Plugins/EleriumUI" "${_deploy_dir}/EleriumUI"
        COMMENT "Deploying EleriumUI ${PROJECT_VERSION} to ${_deploy_dir}"
        VERBATIM
    )
    message(STATUS "EleriumUI: deploy -> ${_deploy_dir} (overwrite ini: ${ELERIUM_DEPLOY_OVERWRITE_INI})")
endforeach()
if(NOT _elerium_deploy_dirs)
    message(STATUS "EleriumUI: no deploy folder set, post-build deploy disabled")
endif()