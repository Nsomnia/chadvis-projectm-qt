# TargetSetup.cmake - common include/link assembly and target definitions:
#   project_lib          static library aggregating engine, UI, and bridge modules
#   ChadVis QML module   attached to project_bridges (URI ChadVis, NO_PLUGIN)
#   chadvis-projectm-qt  main executable

# ---------------------------------------------------------------------------
# Common include directories and link libraries
# ---------------------------------------------------------------------------

# spdlog, fmt, and toml++ come from CMake targets (find_package/CPM);
# PROJECTM_INCLUDE_DIRS is only populated in the Linux pkg-config fallback.
# Do not manually add /usr/local/include: it is already in the compiler's
# implicit include search path and is omitted from compile_commands.json;
# forcing it via add_compile_options would place it after -I/-isystem flags.
set(COMMON_INCLUDES
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/qml_bridge
    ${GLM_INCLUDE_DIRS}
    ${FFMPEG_INCLUDE_DIRS}
    ${PROJECTM_INCLUDE_DIRS}
    ${readerwriterqueue_SOURCE_DIR}
)

# Prepend each target's own include dir so headers match its linked archive
# rather than a newer or conflicting copy in a bare system include directory.
foreach(_paired_pkg IN ITEMS spdlog::spdlog fmt::fmt tomlplusplus::tomlplusplus)
    if(TARGET ${_paired_pkg})
        get_target_property(_paired_includes ${_paired_pkg} INTERFACE_INCLUDE_DIRECTORIES)
        if(_paired_includes)
            list(PREPEND COMMON_INCLUDES ${_paired_includes})
        endif()
    endif()
endforeach()

set(COMMON_LIBS
    Qt6::Core
    Qt6::Gui
    Qt6::Multimedia
    Qt6::Network
    Qt6::Quick
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::Sql
    ${TAGLIB_LIBRARIES}
    ${FFMPEG_LIBRARIES}
    ${PROJECTM_LINK_TARGETS}
    ${PROJECTM_LINK_FLAGS}
    OpenGL::GL
)

set(CPM_LIBS "")
foreach(_cpm_pkg IN ITEMS spdlog fmt tomlplusplus)
    if(TARGET ${_cpm_pkg}::${_cpm_pkg})
        list(APPEND CPM_LIBS ${_cpm_pkg}::${_cpm_pkg})
    elseif(CPM_${_cpm_pkg})
        list(APPEND CPM_LIBS CPM_${_cpm_pkg})
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Application module libraries and BuildConfig header
# ---------------------------------------------------------------------------

# Split application code into per-domain modules so moc/PCH/link closures stay
# isolated and Q_OBJECT edits do not rebuild a monolithic archive.
set(_chadvis_modules
    project_core:UTIL_SOURCES,CORE_SOURCES
    project_audio:AUDIO_SOURCES
    project_visualizer:VISUALIZER_SOURCES
    project_suno:SUNO_SOURCES,SUNO_AUTH_SOURCES
    project_recorder:RECORDER_SOURCES,LYRICS_SOURCES,CHADVIS_POSTPROCESS_SOURCES
    project_bridges:QML_BRIDGE_SOURCES,UI_SOURCES
)
set(_chadvis_generated "${CMAKE_BINARY_DIR}/generated")

foreach(_chadvis_mod_spec IN LISTS _chadvis_modules)
    string(REPLACE ":" ";" _chadvis_parts "${_chadvis_mod_spec}")
    list(GET _chadvis_parts 0 _chadvis_mod)
    list(SUBLIST _chadvis_parts 1 -1 _chadvis_varlist)
    if(_chadvis_varlist)
        string(REPLACE "," ";" _chadvis_vars "${_chadvis_varlist}")
    else()
        set(_chadvis_vars "")
    endif()

    set(_chadvis_srcs "")
    foreach(_chadvis_var IN LISTS _chadvis_vars)
        list(APPEND _chadvis_srcs ${${_chadvis_var}})
    endforeach()

    # qt_add_qml_module requires a STATIC library for project_bridges; keep the
    # remaining modules as OBJECT libraries so AUTOMOC object files are always
    # linked without archive symbol-stripping issues on Linux linkers.
    if(_chadvis_mod STREQUAL "project_bridges")
        add_library(${_chadvis_mod} STATIC ${_chadvis_srcs})
    else()
        add_library(${_chadvis_mod} OBJECT ${_chadvis_srcs})
    endif()

    set_target_properties(${_chadvis_mod} PROPERTIES AUTOMOC ON AUTORCC ON AUTOUIC ON)
    target_include_directories(${_chadvis_mod} PUBLIC ${COMMON_INCLUDES} ${_chadvis_generated})
    target_link_libraries(${_chadvis_mod} PUBLIC ${COMMON_LIBS} ${CPM_LIBS})
    if(NOT CHADVIS_NO_PCH)
        target_precompile_headers(${_chadvis_mod} PRIVATE ${CMAKE_SOURCE_DIR}/src/pch.hpp)
    endif()
endforeach()

target_sources(project_core PRIVATE resources/chadvis-projectm-qt.qrc)

# Place project_bridges before the aggregator on the link line so single-pass
# GNU ld resolves bridge references into the remaining modules.
add_library(project_lib STATIC
    $<TARGET_OBJECTS:project_core>
    $<TARGET_OBJECTS:project_audio>
    $<TARGET_OBJECTS:project_visualizer>
    $<TARGET_OBJECTS:project_suno>
    $<TARGET_OBJECTS:project_recorder>
)
target_link_libraries(project_lib PUBLIC project_bridges)
target_link_libraries(project_bridges PUBLIC project_lib)

# Emit build-time feature flags to BuildConfig.hpp instead of PUBLIC compile
# definitions so changing version.txt does not recompile every translation unit.
if(CHADVIS_HAS_AVFILTER)
    set(_chadvis_has_avfilter_int 1)
else()
    set(_chadvis_has_avfilter_int 0)
endif()
if(CHADVIS_HAVE_AVAES_INIT)
    set(_chadvis_have_avaes_int 1)
else()
    set(_chadvis_have_avaes_int 0)
endif()
set(CHADVIS_HAS_AVFILTER_INT "${_chadvis_has_avfilter_int}")
set(CHADVIS_HAVE_AVAES_INT "${_chadvis_have_avaes_int}")

configure_file(
    "${CMAKE_SOURCE_DIR}/src/core/BuildConfig.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/BuildConfig.hpp"
    @ONLY)
target_include_directories(project_lib INTERFACE
    $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/generated>)
unset(_chadvis_has_avfilter_int)
unset(_chadvis_have_avaes_int)

# ---------------------------------------------------------------------------
# QML module
# ---------------------------------------------------------------------------

qt_policy(SET QTP0001 NEW)
# Keep QTP0004 off until per-directory qmldir files exist; enabling it without
# them breaks relative sibling QML imports at runtime.

set_source_files_properties(src/qml/styles/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(src/qml/styles/ThemeDefinitions.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(project_bridges
    URI ChadVis
    VERSION 1.0
    QML_FILES ${QML_SOURCES}
    SOURCES ${QML_BRIDGE_SOURCES}
    RESOURCES
        resources/icons/play.svg
        resources/icons/pause.svg
        resources/icons/stop.svg
        resources/icons/next.svg
        resources/icons/prev.svg
        resources/icons/record.svg
        resources/icons/shuffle.svg
        resources/icons/expand.svg
        resources/icons/volume-high.svg
        resources/icons/volume-mute.svg
        resources/icons/plus.svg
        resources/icons/clear.svg
        resources/icons/star-filled.svg
        resources/icons/star-outline.svg
        resources/icons/delete.svg
        resources/icons/random.svg
        resources/icons/blacklist.svg
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/ChadVis
    NO_PLUGIN
)

# ---------------------------------------------------------------------------
# Main executable and macOS bundle
# ---------------------------------------------------------------------------

add_executable(chadvis-projectm-qt src/main.cpp)
target_link_libraries(chadvis-projectm-qt PRIVATE project_lib)

if(APPLE)
    target_sources(chadvis-projectm-qt PRIVATE resources/ChadVis.icns)
    set_source_files_properties(resources/ChadVis.icns PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)

    get_target_property(CHADVIS_BUNDLE_EXECUTABLE chadvis-projectm-qt OUTPUT_NAME)
    if(NOT CHADVIS_BUNDLE_EXECUTABLE)
        get_target_property(CHADVIS_BUNDLE_EXECUTABLE chadvis-projectm-qt NAME)
    endif()

    # Default LSMinimumSystemVersion to CMAKE_OSX_DEPLOYMENT_TARGET, falling
    # back to the measured floor (14.0) of the linked Qt build.
    set(CHADVIS_MACOS_MIN_VERSION "${CMAKE_OSX_DEPLOYMENT_TARGET}" CACHE STRING
        "Minimum macOS version recorded as LSMinimumSystemVersion (defaults to CMAKE_OSX_DEPLOYMENT_TARGET, then 14.0).")
    if(NOT CHADVIS_MACOS_MIN_VERSION)
        set(CHADVIS_MACOS_MIN_VERSION "14.0")
    endif()

    set(CHADVIS_BUNDLE_IDENTIFIER "com.chadvis.app" CACHE STRING
        "CFBundleIdentifier / reverse-DNS identifier for the macOS bundle")

    foreach(_chadvis_plist_var IN ITEMS
            CHADVIS_BUNDLE_EXECUTABLE
            CHADVIS_BUNDLE_IDENTIFIER
            CHADVIS_MACOS_MIN_VERSION
            PROJECT_VERSION)
        if("${${_chadvis_plist_var}}" STREQUAL "")
            message(FATAL_ERROR
                "cmake/Info.plist.in requires non-empty @${_chadvis_plist_var}@.")
        endif()
    endforeach()
    unset(_chadvis_plist_var)

    configure_file(
        "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
        "${CMAKE_BINARY_DIR}/Info.plist"
        @ONLY)

    set_target_properties(chadvis-projectm-qt PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_BINARY_DIR}/Info.plist"
        MACOSX_BUNDLE_BUNDLE_NAME "ChadVis"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${CHADVIS_BUNDLE_IDENTIFIER}"
        MACOSX_BUNDLE_LONG_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        INSTALL_RPATH "@executable_path/../Frameworks"
    )

    # Fast-iteration builds may omit Contents/Frameworks; point at the build
    # Qt lib dir so @rpath Qt frameworks load locally without shipping that path.
    if(CHADVIS_FAST_ITERATION AND QT6_INSTALL_PREFIX)
        set_property(TARGET chadvis-projectm-qt APPEND PROPERTY
            INSTALL_RPATH "${QT6_INSTALL_PREFIX}/lib")
    endif()

    option(CHADVIS_DEPLOY_BUNDLE
        "Populate the macOS bundle with its Qt frameworks, plugins, and dylib closure via macdeployqt."
        ON)
    option(CHADVIS_FORCE_DEPLOY
        "Run macOS bundle deployment even in the fast-iteration profile."
        OFF)

    set(_chadvis_do_deploy ${CHADVIS_DEPLOY_BUNDLE})
    if(_chadvis_do_deploy AND NOT CHADVIS_FORCE_DEPLOY
       AND CHADVIS_FAST_ITERATION AND CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(_chadvis_do_deploy OFF)
        message(STATUS
            "macOS bundle: deployment suppressed for Debug fast-iteration profile "
            "(use a Release build to ship, or set -DCHADVIS_FORCE_DEPLOY=ON).")
    endif()

    if(NOT CHADVIS_MACDEPLOYQT)
        get_filename_component(_chadvis_qt_prefix "${Qt6Core_DIR}/../../.." ABSOLUTE)
        find_program(CHADVIS_MACDEPLOYQT
            NAMES macdeployqt6 macdeployqt
            HINTS "${_chadvis_qt_prefix}/bin"
            DOC "Path to macdeployqt for self-contained macOS bundle deployment")
        unset(_chadvis_qt_prefix)
    endif()

    if(_chadvis_do_deploy)
        if(NOT CHADVIS_MACDEPLOYQT)
            message(FATAL_ERROR
                "CHADVIS_DEPLOY_BUNDLE is ON but macdeployqt was not found. "
                "Install Qt deployment tools, pass -DCHADVIS_MACDEPLOYQT=/path/to/macdeployqt, "
                "or set -DCHADVIS_DEPLOY_BUNDLE=OFF.")
        endif()

        # Generate a helper CMake script for three post-build stages:
        #   STAGE=deploy : copy non-framework Mach-O closure into Contents/Frameworks
        #                  and rewrite dependencies to @rpath/<soname>
        #   STAGE=fill   : resolve any remaining @rpath/@loader_path/absolute non-system
        #                  dependencies (including transitive deps of macdeployqt outputs)
        #   STAGE=verify : fail the build if any non-system load path is non-relocatable
        #                  or missing inside the bundle, or LC_RPATH is missing
        set(CHADVIS_DEPLOY_DYLIB_SCRIPT "${CMAKE_BINARY_DIR}/chadvis-deploy-dylibs.cmake")
        file(WRITE "${CHADVIS_DEPLOY_DYLIB_SCRIPT}" [==[
# Generated by cmake/TargetSetup.cmake -- do not edit, do not commit.
# Required variables: STAGE, EXECUTABLE, FRAMEWORKS_DIR.

foreach(_required IN ITEMS STAGE EXECUTABLE FRAMEWORKS_DIR)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "${_required} was not passed to the deploy script")
    endif()
endforeach()

if(POLICY CMP0007)
    cmake_policy(SET CMP0007 NEW)
endif()

function(_is_system_dep dep out)
    if(dep MATCHES "^@" OR dep MATCHES "^/usr/lib/" OR dep MATCHES "^/System/"
       OR dep MATCHES "^/Library/Frameworks/")
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

function(_is_framework_dep dep out)
    if(dep MATCHES "\\.framework/")
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

function(_deps_of macho out)
    execute_process(
        COMMAND otool -L "${macho}"
        OUTPUT_VARIABLE _raw
        RESULT_VARIABLE _rc
        ERROR_VARIABLE _err)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "otool -L failed on ${macho}: ${_err}")
    endif()

    # Exclude the binary's own install name (LC_ID) reported as the first line.
    set(_self_id "")
    execute_process(
        COMMAND otool -D "${macho}"
        OUTPUT_VARIABLE _id_raw
        RESULT_VARIABLE _id_rc
        ERROR_QUIET)
    if(_id_rc EQUAL 0)
        string(REPLACE "\n" ";" _id_lines "${_id_raw}")
        list(REMOVE_ITEM _id_lines "")
        list(LENGTH _id_lines _id_count)
        if(_id_count GREATER 1)
            list(GET _id_lines 1 _self_id)
            string(STRIP "${_self_id}" _self_id)
        endif()
    endif()

    set(_list "")
    string(REPLACE "\n" ";" _lines "${_raw}")
    foreach(_line IN LISTS _lines)
        if(_line MATCHES "^[ \t]")
            string(REGEX REPLACE "^[ \t]+" "" _dep "${_line}")
            string(REGEX REPLACE " *\\(compatibility version.*$" "" _dep "${_dep}")
            if(_dep AND (_self_id STREQUAL "" OR NOT _dep STREQUAL _self_id))
                list(APPEND _list "${_dep}")
            endif()
        endif()
    endforeach()
    set(${out} "${_list}" PARENT_SCOPE)
endfunction()

function(_resolves_in_bundle dep out)
    get_filename_component(_macos_dir "${EXECUTABLE}" DIRECTORY)
    if(dep MATCHES "^@rpath/(.*)$")
        set(_candidate "${FRAMEWORKS_DIR}/${CMAKE_MATCH_1}")
    elseif(dep MATCHES "^@executable_path/(.*)$")
        set(_candidate "${_macos_dir}/${CMAKE_MATCH_1}")
    elseif(dep MATCHES "^@loader_path/(.*)$")
        get_filename_component(_loader_dir "${macho}" DIRECTORY)
        set(_candidate "${_loader_dir}/${CMAKE_MATCH_1}")
    else()
        set(_candidate "")
    endif()
    if(_candidate AND EXISTS "${_candidate}")
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

function(_rpaths_of macho out)
    get_filename_component(_macho_dir "${macho}" DIRECTORY)
    get_filename_component(_exe_dir "${EXECUTABLE}" DIRECTORY)
    execute_process(COMMAND otool -l "${macho}" OUTPUT_VARIABLE _raw RESULT_VARIABLE _rc)
    set(_list "")
    if(_rc EQUAL 0)
        string(REPLACE "\n" ";" _lines "${_raw}")
        set(_in FALSE)
        foreach(_line IN LISTS _lines)
            if(_line MATCHES "cmd LC_RPATH")
                set(_in TRUE)
            elseif(_in AND _line MATCHES "path (.*) \\(offset")
                set(_p "${CMAKE_MATCH_1}")
                string(REPLACE "@loader_path" "${_macho_dir}" _p "${_p}")
                string(REPLACE "@executable_path" "${_exe_dir}" _p "${_p}")
                list(APPEND _list "${_p}")
                set(_in FALSE)
            endif()
        endforeach()
    endif()
    set(${out} "${_list}" PARENT_SCOPE)
endfunction()

function(_bundle_machos out)
    file(GLOB _flat "${FRAMEWORKS_DIR}/*.dylib")
    file(GLOB _versioned "${FRAMEWORKS_DIR}/*.framework/Versions/*/*")
    set(_list "${EXECUTABLE}")
    set(_seen "")
    foreach(_candidate IN LISTS _flat _versioned)
        if(IS_DIRECTORY "${_candidate}")
            continue()
        endif()
        # Deduplicate via REALPATH so Versions/Current symlinks are not scanned twice.
        get_filename_component(_real "${_candidate}" REALPATH)
        list(FIND _seen "${_real}" _slot)
        if(_slot EQUAL -1)
            list(APPEND _seen "${_real}")
            list(APPEND _list "${_candidate}")
        endif()
    endforeach()
    set(${out} "${_list}" PARENT_SCOPE)
endfunction()

if(STAGE STREQUAL "verify")
    _bundle_machos(_verify_machos)
    set(_bad "")
    foreach(_macho IN LISTS _verify_machos)
        _deps_of("${_macho}" _all)
        foreach(_dep IN LISTS _all)
            _is_system_dep("${_dep}" _sys)
            if(NOT _sys)
                list(APPEND _bad "${_macho} -> ${_dep} (absolute)")
                continue()
            endif()
            if(NOT _dep MATCHES "^@")
                continue()
            endif()
            _resolves_in_bundle("${_dep}" _ok)
            if(NOT _ok)
                list(APPEND _bad "${_macho} -> ${_dep} (missing in bundle)")
            endif()
        endforeach()
    endforeach()

    execute_process(
        COMMAND otool -l "${EXECUTABLE}"
        OUTPUT_VARIABLE _loadcmds
        RESULT_VARIABLE _rc)
    set(_rpaths "")
    if(_rc EQUAL 0)
        string(REPLACE "\n" ";" _lc_lines "${_loadcmds}")
        set(_in_rpath FALSE)
        foreach(_lc IN LISTS _lc_lines)
            if(_lc MATCHES "cmd LC_RPATH")
                set(_in_rpath TRUE)
            elseif(_lc MATCHES "path ")
                if(_in_rpath)
                    string(REGEX REPLACE "^[ \t]*path (.*) \\(offset.*$" "\\1" _p "${_lc}")
                    list(APPEND _rpaths "${_p}")
                endif()
                set(_in_rpath FALSE)
            endif()
        endforeach()
    endif()
    list(REMOVE_DUPLICATES _rpaths)
    list(FIND _rpaths "@executable_path/../Frameworks" _rpath_index)
    if(_rpath_index EQUAL -1)
        list(APPEND _bad "no LC_RPATH of @executable_path/../Frameworks")
    endif()

    if(_bad)
        string(REPLACE ";" "\n    " _pretty "${_bad}")
        message(FATAL_ERROR
            "Bundle is not relocatable (${EXECUTABLE}):\n    ${_pretty}")
    endif()
    message(STATUS
        "Bundle verified: no absolute non-system load paths, "
        "LC_RPATH @executable_path/../Frameworks present")
    return()
endif()

if(STAGE STREQUAL "fill")
    set(_preferred "/usr/local/lib" "/opt/local/lib" "/opt/homebrew/lib")
    foreach(_pass RANGE 0 8)
        set(_changed FALSE)
        _bundle_machos(_fill_machos)
        foreach(_macho IN LISTS _fill_machos)
            _deps_of("${_macho}" _deps)
            _rpaths_of("${_macho}" _rpaths)
            foreach(_dep IN LISTS _deps)
                if(_dep MATCHES "^@rpath/(.*)$")
                    set(_rel "${CMAKE_MATCH_1}")
                    set(_absolute FALSE)
                elseif(_dep MATCHES "^@(loader|executable)_path/(.*)$")
                    set(_rel "${CMAKE_MATCH_2}")
                    set(_absolute FALSE)
                elseif(_dep MATCHES "^/")
                    set(_rel "")
                    set(_absolute TRUE)
                else()
                    continue()
                endif()

                _resolves_in_bundle("${_dep}" _ok)
                if(_ok)
                    continue()
                endif()
                if(_absolute)
                    _is_system_dep("${_dep}" _sys)
                    if(_sys)
                        continue()
                    endif()
                endif()

                get_filename_component(_base "${_dep}" NAME)
                if(_rel MATCHES "\\.framework/" OR _base MATCHES "\\.framework$")
                    message(FATAL_ERROR
                        "${_macho} references framework ${_dep} missing from bundle; "
                        "macdeployqt owns framework bundles.")
                endif()

                set(_found "")
                if(_absolute AND EXISTS "${_dep}")
                    get_filename_component(_found "${_dep}" REALPATH)
                endif()
                if(NOT _found)
                    get_filename_component(_here "${_macho}" DIRECTORY)
                    if(EXISTS "${_here}/${_base}")
                        get_filename_component(_found "${_here}/${_base}" REALPATH)
                    endif()
                endif()
                if(NOT _found)
                    foreach(_dir IN LISTS _rpaths _preferred)
                        if(EXISTS "${_dir}/${_base}")
                            get_filename_component(_found "${_dir}/${_base}" REALPATH)
                            break()
                        endif()
                    endforeach()
                endif()
                if(NOT _found)
                    file(GLOB _keg "/opt/homebrew/opt/*/lib/${_base}"
                         "/usr/local/opt/*/lib/${_base}"
                         "/opt/local/lib/${_base}")
                    if(_keg)
                        list(GET _keg 0 _found)
                        get_filename_component(_found "${_found}" REALPATH)
                    endif()
                endif()
                if(NOT _found)
                    message(FATAL_ERROR
                        "Cannot resolve '${_dep}' referenced by ${_macho} in bundle, "
                        "adjacent directory, rpaths (${_rpaths}), prefixes (${_preferred}), "
                        "or keg lib directories.")
                endif()

                set(_soname "${_rel}")
                if(_soname STREQUAL "" OR _soname MATCHES "/")
                    set(_soname "${_base}")
                endif()
                if(EXISTS "${FRAMEWORKS_DIR}/${_soname}")
                    message(STATUS "  ${_soname} already present for ${_macho}")
                else()
                    set(_changed TRUE)
                    configure_file("${_found}" "${FRAMEWORKS_DIR}/${_soname}" COPYONLY)
                    file(CHMOD "${FRAMEWORKS_DIR}/${_soname}"
                         PERMISSIONS
                             OWNER_READ OWNER_WRITE OWNER_EXECUTE
                             GROUP_READ GROUP_EXECUTE
                             WORLD_READ WORLD_EXECUTE)
                    execute_process(
                        COMMAND install_name_tool -id "@rpath/${_soname}"
                                "${FRAMEWORKS_DIR}/${_soname}"
                        RESULT_VARIABLE _rc ERROR_VARIABLE _err)
                    if(NOT _rc EQUAL 0)
                        message(FATAL_ERROR "install_name_tool -id failed on ${_soname}: ${_err}")
                    endif()
                    message(STATUS "  filled ${_soname} (from ${_found}) for ${_macho}")
                endif()

                if(NOT _dep STREQUAL "@rpath/${_soname}")
                    set(_changed TRUE)
                    execute_process(
                        COMMAND install_name_tool -change "${_dep}" "@rpath/${_soname}"
                                "${_macho}"
                        RESULT_VARIABLE _rc ERROR_VARIABLE _err)
                    if(NOT _rc EQUAL 0)
                        message(FATAL_ERROR
                            "install_name_tool -change failed on ${_macho}: ${_err}")
                    endif()
                endif()
            endforeach()
        endforeach()
        if(NOT _changed)
            return()
        endif()
    endforeach()
    message(FATAL_ERROR "Bundle fill did not converge within 9 passes.")
endif()

if(NOT STAGE STREQUAL "deploy")
    message(FATAL_ERROR "Unknown STAGE '${STAGE}' (expected deploy, fill, or verify)")
endif()

file(MAKE_DIRECTORY "${FRAMEWORKS_DIR}")

set(_seen "")
set(_copied "")
set(_deployed "")
set(_frameworks "")
set(_worklist "${EXECUTABLE}")
set(_checked "")

message(STATUS "Deploying non-Qt dylib closure into ${FRAMEWORKS_DIR}")

while(_worklist)
    # Pass variable name (unquoted) to list(POP_FRONT).
    list(POP_FRONT _worklist _macho)
    _deps_of("${_macho}" _deps)
    set(_args "")
    foreach(_dep IN LISTS _deps)
        _is_system_dep("${_dep}" _sys)
        if(_sys)
            continue()
        endif()
        _is_framework_dep("${_dep}" _fw)
        if(_fw)
            list(APPEND _frameworks "${_dep}")
            continue()
        endif()

        if(NOT EXISTS "${_dep}")
            message(FATAL_ERROR
                "Dependency '${_dep}' of ${_macho} does not exist on this machine.")
        endif()

        get_filename_component(_soname "${_dep}" NAME)
        # Key by REALPATH so symlinked opt/ and versioned Cellar/ paths for the
        # same underlying library are copied once.
        get_filename_component(_real "${_dep}" REALPATH)

        string(FIND "${_deployed}" "soname=${_soname};" _slot)
        if(_slot EQUAL -1)
            configure_file("${_real}" "${FRAMEWORKS_DIR}/${_soname}" COPYONLY)
            # Ensure writable/executable permissions so macdeployqt can strip/rewrite.
            file(CHMOD "${FRAMEWORKS_DIR}/${_soname}"
                 PERMISSIONS
                     OWNER_READ OWNER_WRITE OWNER_EXECUTE
                     GROUP_READ GROUP_EXECUTE
                     WORLD_READ WORLD_EXECUTE)
            list(APPEND _seen "${_real}")
            list(APPEND _copied "${_soname}")
            list(APPEND _deployed "soname=${_soname};realpath=${_real}")

            execute_process(
                COMMAND install_name_tool -id "@rpath/${_soname}"
                        "${FRAMEWORKS_DIR}/${_soname}"
                RESULT_VARIABLE _rc ERROR_VARIABLE _err)
            if(NOT _rc EQUAL 0)
                message(FATAL_ERROR "install_name_tool -id failed on ${_soname}: ${_err}")
            endif()

            list(APPEND _worklist "${FRAMEWORKS_DIR}/${_soname}")
        else()
            string(REGEX MATCH "soname=${_soname};realpath=[^;]*" _entry "${_deployed}")
            if(NOT _entry MATCHES "realpath=${_real}$")
                message(FATAL_ERROR
                    "SONAME collision for '${_soname}' in Contents/Frameworks: "
                    "${_real} vs ${_entry}.")
            endif()
        endif()

        list(APPEND _args -change "${_dep}" "@rpath/${_soname}")
    endforeach()

    if(_args)
        execute_process(
            COMMAND install_name_tool ${_args} "${_macho}"
            RESULT_VARIABLE _rc ERROR_VARIABLE _err)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "install_name_tool failed on ${_macho}: ${_err}")
        endif()
    endif()
    list(APPEND _checked "${_macho}")
endwhile()

if(_frameworks)
    list(REMOVE_DUPLICATES _frameworks)
    message(STATUS "  ${_frameworks} left to macdeployqt")
endif()

set(_unresolved "")
foreach(_macho IN LISTS _checked)
    _deps_of("${_macho}" _deps)
    foreach(_dep IN LISTS _deps)
        _is_system_dep("${_dep}" _sys)
        if(_sys)
            continue()
        endif()
        _is_framework_dep("${_dep}" _fw)
        if(_fw)
            continue()
        endif()
        _resolves_in_bundle("${_dep}" _ok)
        if(NOT _ok)
            list(APPEND _unresolved "${_macho} -> ${_dep}")
        endif()
    endforeach()
endforeach()
if(_unresolved)
    string(REPLACE ";" "\n    " _pretty "${_unresolved}")
    message(FATAL_ERROR "Dylib deployment left unresolved references:\n    ${_pretty}")
endif()

list(LENGTH _copied _copied_count)
message(STATUS "Deployed ${_copied_count} non-Qt dylib(s) into Contents/Frameworks")
]==])

        add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
            COMMAND "${CMAKE_COMMAND}"
                    -DSTAGE=deploy
                    -DEXECUTABLE=$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>/Contents/MacOS/$<TARGET_FILE_BASE_NAME:chadvis-projectm-qt>
                    -DFRAMEWORKS_DIR=$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>/Contents/Frameworks
                    -P "${CHADVIS_DEPLOY_DYLIB_SCRIPT}"
            COMMENT "Deploying non-Qt dylib closure into the macOS bundle"
            VERBATIM)

        # Pass -qmldir=${CMAKE_SOURCE_DIR}/src/qml so macdeployqt deploys QML
        # runtime modules even though QML sources are compiled into resources.
        add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
            COMMAND "${CHADVIS_MACDEPLOYQT}"
                    "$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>"
                    -verbose=1
                    -qmldir=${CMAKE_SOURCE_DIR}/src/qml
            COMMENT "Deploying Qt frameworks, plugins, and QML modules (${CHADVIS_MACDEPLOYQT})"
            VERBATIM)

        add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
            COMMAND "${CMAKE_COMMAND}"
                    -DSTAGE=fill
                    -DEXECUTABLE=$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>/Contents/MacOS/$<TARGET_FILE_BASE_NAME:chadvis-projectm-qt>
                    -DFRAMEWORKS_DIR=$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>/Contents/Frameworks
                    -P "${CHADVIS_DEPLOY_DYLIB_SCRIPT}"
            COMMENT "Filling unresolved bundle dependencies after macdeployqt"
            VERBATIM)

        add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
            COMMAND "${CMAKE_COMMAND}"
                    -DSTAGE=verify
                    -DEXECUTABLE=$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>/Contents/MacOS/$<TARGET_FILE_BASE_NAME:chadvis-projectm-qt>
                    -DFRAMEWORKS_DIR=$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>/Contents/Frameworks
                    -P "${CHADVIS_DEPLOY_DYLIB_SCRIPT}"
            COMMENT "Verifying bundle relocatability"
            VERBATIM)
    endif()

    # Code signing runs last so load-command rewrites and qt.conf placement
    # happen before signing. Use ad-hoc ("-") when no identity is provided;
    # notarization/stapling remains an external release step.
    set(CHADVIS_CODESIGN_IDENTITY "$ENV{CHADVIS_CODESIGN_IDENTITY}" CACHE STRING
        "codesign identity for the macOS bundle ('-' or empty for ad-hoc, or a Developer ID)")

    if(CHADVIS_CODESIGN_IDENTITY STREQUAL "")
        set(_chadvis_sign_identity "-")
        set(_chadvis_sign_extra "")
        set(_chadvis_sign_note "ad-hoc (no identity set)")
    else()
        set(_chadvis_sign_identity "${CHADVIS_CODESIGN_IDENTITY}")
        set(_chadvis_sign_extra --options runtime --timestamp)
        set(_chadvis_sign_note "'${_chadvis_sign_identity}' (hardened runtime, timestamped)")
    endif()

    # Install qt.conf before signing when deployed so plugin paths survive
    # renaming the .app directory; remove stale deployed subdirs when suppressed.
    if(_chadvis_do_deploy)
        add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "$<TARGET_BUNDLE_CONTENT_DIR:chadvis-projectm-qt>/Resources"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle-qt.conf"
                    "$<TARGET_BUNDLE_CONTENT_DIR:chadvis-projectm-qt>/Resources/qt.conf"
            COMMENT "Installing bundle qt.conf"
            VERBATIM)
    else()
        add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E remove_directory
                    "$<TARGET_BUNDLE_CONTENT_DIR:chadvis-projectm-qt>/Frameworks"
            COMMAND "${CMAKE_COMMAND}" -E remove_directory
                    "$<TARGET_BUNDLE_CONTENT_DIR:chadvis-projectm-qt>/PlugIns"
            COMMAND "${CMAKE_COMMAND}" -E remove_directory
                    "$<TARGET_BUNDLE_CONTENT_DIR:chadvis-projectm-qt>/Resources/qml"
            COMMAND "${CMAKE_COMMAND}" -E rm -f
                    "$<TARGET_BUNDLE_CONTENT_DIR:chadvis-projectm-qt>/Resources/qt.conf"
            COMMENT "Cleaning deployed bundle subdirectories for suppressed deploy"
            VERBATIM)
    endif()

    add_custom_command(TARGET chadvis-projectm-qt POST_BUILD
        COMMAND codesign --force --deep --sign "${_chadvis_sign_identity}"
                ${_chadvis_sign_extra}
                "$<TARGET_BUNDLE_DIR:chadvis-projectm-qt>"
        COMMENT "Code-signing the macOS bundle: ${_chadvis_sign_note}"
        VERBATIM)

    message(STATUS
        "macOS bundle: ${CHADVIS_BUNDLE_IDENTIFIER} ${PROJECT_VERSION}, "
        "LSMinimumSystemVersion ${CHADVIS_MACOS_MIN_VERSION}, "
        "signing ${_chadvis_sign_note}")

    unset(_chadvis_sign_identity)
    unset(_chadvis_sign_extra)
    unset(_chadvis_sign_note)
endif()

# ---------------------------------------------------------------------------
# Auth keychain backends
# ---------------------------------------------------------------------------

option(CHADVIS_NO_KEYCHAIN
    "Disable OS keychain secret storage and use the file-backed fallback"
    OFF)

if(APPLE AND NOT CHADVIS_NO_KEYCHAIN)
    find_library(SECURITY_FRAMEWORK Security REQUIRED)
    target_compile_definitions(project_suno PUBLIC CHADVIS_HAS_KEYCHAIN)
    # Link on project_lib as well so OBJECT-library consumers pull Security.
    target_link_libraries(project_lib PUBLIC ${SECURITY_FRAMEWORK})
endif()

if(WIN32 AND NOT CHADVIS_NO_KEYCHAIN)
    target_compile_definitions(project_suno PUBLIC CHADVIS_HAS_WIN32_CREDENTIALS)
endif()

if(UNIX AND NOT APPLE AND NOT CHADVIS_NO_KEYCHAIN)
    # Use QtDBus instead of libsecret to avoid spinning a GMainContext inside Qt.
    target_link_libraries(project_suno PUBLIC Qt6::DBus)
    target_compile_definitions(project_suno PUBLIC CHADVIS_HAS_SECRET_SERVICE)
    target_link_libraries(project_lib PUBLIC Qt6::DBus)
endif()

# ---------------------------------------------------------------------------
# Optional soxr resampler engine
# ---------------------------------------------------------------------------

# Engine selection ("soxr") is a runtime AVOption in libswresample; whether
# the linked FFmpeg supports it cannot be reliably known at configure time, so
# this block reports status and exposes CHADVIS_USE_SOXR_ENGINE without linking
# soxr directly or adding it to required FFmpeg components.
option(CHADVIS_USE_SOXR_ENGINE
    "Request libswresample's soxr engine when supported by the linked FFmpeg; otherwise fall back to libswresample's default resampler"
    ON)

if(PKG_CONFIG_FOUND)
    pkg_check_modules(SOXR QUIET soxr)
endif()

if(SOXR_FOUND)
    message(STATUS
        "Resampler: libsoxr ${SOXR_VERSION} found (usable only if linked FFmpeg was built with --enable-libsoxr).")
else()
    message(STATUS
        "Resampler: libsoxr not found; runtime probe will use libswresample's default resampler if needed.")
endif()

if(NOT CHADVIS_USE_SOXR_ENGINE)
    message(STATUS "Resampler: soxr disabled via CHADVIS_USE_SOXR_ENGINE=0")
    target_compile_definitions(project_recorder PUBLIC CHADVIS_USE_SOXR_ENGINE=0)
endif()
