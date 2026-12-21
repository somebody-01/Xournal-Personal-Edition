cmake_minimum_required(VERSION 3.12)
cmake_policy(VERSION 3.12)

file(GLOB_RECURSE xournalpp_sources *.cpp *.h)

if(NOT ENABLE_AUDIO)
    list(FILTER xournalpp_sources EXCLUDE REGEX "${PROJECT_SOURCE_DIR}/src/core/audio/.*" )
    list(FILTER xournalpp_sources EXCLUDE REGEX "${PROJECT_SOURCE_DIR}/src/core/control/AudioController.cpp" )
endif()
set(xournalpp_include_dirs "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(xournalpp-core STATIC ${xournalpp_sources})
set(shortcut_sources "${CMAKE_CURRENT_SOURCE_DIR}/desktop/shortcut-actions")
foreach(module main tablet_actions tablet_accels tablet_library tablet_settings)
    set(script "${shortcut_sources}/${module}.lua")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${script}")
    file(READ "${script}" "script_${module}")
endforeach()
configure_file(desktop/ShortcutScripts.h.in ShortcutScripts.h @ONLY)

# Only these eight versioned files seed a new Personal profile. Embed the bytes, including UTF-8
# labels and the exact preset values, independently of the compiler's source character set.
set(personal_default_entries "")
foreach(relative IN ITEMS
        settings.xml
        toolbar.ini
        plugin-settings/TabletShortcuts/named-actions-v2.tsv
        tool-width-presets/eraser-medium.mm
        tool-width-presets/eraser-thick.mm
        tool-width-presets/highlighter-medium.mm
        tool-width-presets/pen-medium.mm
        tool-width-presets/pen-thick.mm)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/desktop/personal-defaults/${relative}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(READ "${input}" bytes HEX)
    string(REGEX REPLACE "(..)" "\\\\x\\1" bytes "${bytes}")
    string(APPEND personal_default_entries "        {\"${relative}\", \"${bytes}\"},\n")
endforeach()
configure_file(desktop/PersonalDefaultsData.h.in PersonalDefaultsData.h @ONLY)

target_include_directories(xournalpp-core PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(xournalpp-core PUBLIC ${PROJECT_CXX_FEATURES})
target_compile_features(xournalpp-core PUBLIC cxx_std_20)
target_link_libraries(xournalpp-core
        PRIVATE xoj::util ${xournalpp_LDFLAGS}
        PUBLIC xoj::defaults xoj::external_modules
        )
target_include_directories(xournalpp-core PUBLIC ${xournalpp_include_dirs})
if(WIN32)
    # Link the local static parser. No extra runtime DLL or fetched dependencies.
    find_package(jsoncpp CONFIG REQUIRED)
    target_link_libraries(xournalpp-core PRIVATE jsoncpp_static winhttp)
endif()
add_library(xoj::core ALIAS xournalpp-core)
