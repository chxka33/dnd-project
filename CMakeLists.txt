cmake_minimum_required(VERSION 3.16)

# Должно быть задано до project(): иначе SFML подставит своё значение (13.0) для всего проекта.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()
option(DND_MACOS_UNIVERSAL "Build a universal (arm64 + x86_64) macOS binary" OFF)
if(DND_MACOS_UNIVERSAL)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures" FORCE)
endif()

project(dnd_project VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)

FetchContent_Declare(SFML
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG        2.6.x
    GIT_SHALLOW    TRUE)

# Проекту нужны только graphics/window/system. Аудио и сеть не используются
# и не должны собираться вместе с SFML.
set(SFML_BUILD_AUDIO OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_TEST_SUITE OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_DOC OFF CACHE BOOL "" FORCE)

FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.89.9
    GIT_SHALLOW    TRUE)

set(IMGUI_SFML_FIND_SFML OFF CACHE BOOL "" FORCE)

# Патч imgui-sfml v2.6 для SFML 2.6.x на новых libc++ (Xcode 16+):
# toUtf8() теперь возвращает sf::U8String, а не std::basic_string<std::uint8_t>.
# Скрипт генерируется сюда же, отдельный файл не нужен. Выполняется в каталоге исходников imgui-sfml.
set(DND_IMGUI_SFML_PATCH ${CMAKE_BINARY_DIR}/patch_imgui_sfml.cmake)
file(WRITE ${DND_IMGUI_SFML_PATCH} [=[
file(READ "imgui-SFML.cpp" _content)
string(REPLACE
    "std::basic_string<std::uint8_t> tmp = sf::Clipboard::getString().toUtf8();"
    "auto tmp = sf::Clipboard::getString().toUtf8();"
    _content "${_content}")
file(WRITE "imgui-SFML.cpp" "${_content}")
]=])

FetchContent_Declare(imgui-sfml
    GIT_REPOSITORY https://github.com/SFML/imgui-sfml.git
    GIT_TAG        v2.6
    GIT_SHALLOW    TRUE
    # Совместимость с SFML 2.6.x на новых libc++ (Xcode 16+), см. скрипт выше
    PATCH_COMMAND  ${CMAKE_COMMAND} -P ${DND_IMGUI_SFML_PATCH})

FetchContent_MakeAvailable(nlohmann_json SFML imgui)

set(IMGUI_DIR ${imgui_SOURCE_DIR})

FetchContent_MakeAvailable(imgui-sfml)

# Системные окна открытия / сохранения файлов (Finder, Проводник Windows, GTK/Portal/zenity/kdialog на Linux).
option(DND_ENABLE_NFD "Use nativefiledialog-extended for system file dialogs" ON)
set(DND_USE_NFD ${DND_ENABLE_NFD})
if(DND_USE_NFD AND UNIX AND NOT APPLE)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(DND_GTK3 QUIET gtk+-3.0)
        if(NOT DND_GTK3_FOUND)
            pkg_check_modules(DND_DBUS QUIET dbus-1)
            if(DND_DBUS_FOUND)
                set(NFD_PORTAL ON CACHE BOOL "" FORCE)
            else()
                set(DND_USE_NFD OFF)
            endif()
        endif()
    else()
        set(DND_USE_NFD OFF)
    endif()
    if(NOT DND_USE_NFD)
        message(STATUS "nfd disabled on Linux (gtk+-3.0 / dbus-1 dev packages not found); using zenity/kdialog fallback")
    endif()
endif()

if(DND_USE_NFD)
    set(NFD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(NFD_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(nfd
        GIT_REPOSITORY https://github.com/btzy/nativefiledialog-extended.git
        GIT_TAG        v1.2.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(nfd)
endif()

file(GLOB_RECURSE DND_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM DND_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)

add_library(dnd_core STATIC ${DND_SOURCES})
target_include_directories(dnd_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(dnd_core PUBLIC
    sfml-graphics
    sfml-window
    sfml-system
    ImGui-SFML::ImGui-SFML
    nlohmann_json::nlohmann_json)

if(DND_USE_NFD AND TARGET nfd::nfd)
    target_link_libraries(dnd_core PUBLIC nfd::nfd)
    target_compile_definitions(dnd_core PRIVATE DND_HAS_NFD=1)
elseif(DND_USE_NFD AND TARGET nfd)
    target_link_libraries(dnd_core PUBLIC nfd)
    target_compile_definitions(dnd_core PRIVATE DND_HAS_NFD=1)
else()
    target_compile_definitions(dnd_core PRIVATE DND_HAS_NFD=0)
endif()

if(WIN32)
    target_link_libraries(dnd_core PUBLIC shell32)
elseif(UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
    find_package(X11 REQUIRED)
    target_link_libraries(dnd_core PUBLIC Threads::Threads PRIVATE X11::X11)
endif()

if(MSVC)
    target_compile_options(dnd_core PUBLIC /W4 /permissive- /utf-8)
else()
    target_compile_options(dnd_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_compile_definitions(dnd_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(APPLE)
    set(DND_MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dnd-project.icns")
    set_source_files_properties("${DND_MACOS_ICON}" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")
    add_executable(dnd_project MACOSX_BUNDLE src/main.cpp "${DND_MACOS_ICON}")
    set_target_properties(dnd_project PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "dnd_project"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.dndproject.dnd_project"
        MACOSX_BUNDLE_ICON_FILE "dnd-project.icns"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        BUILD_RPATH "@executable_path"
        INSTALL_RPATH "@executable_path"
        BUILD_WITH_INSTALL_RPATH TRUE)
elseif(WIN32)
    add_executable(dnd_project src/main.cpp "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dnd-project.rc")
else()
    add_executable(dnd_project src/main.cpp)
endif()

if(UNIX AND NOT APPLE)
    set(DND_DESKTOP_EXEC "${CMAKE_BINARY_DIR}/dnd_project")
    set(DND_DESKTOP_PATH "${CMAKE_BINARY_DIR}")
    set(DND_DESKTOP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dnd-project.png")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dnd-project.desktop.in"
        "${CMAKE_BINARY_DIR}/dnd-project.desktop"
        @ONLY)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dnd-project.desktop"
        DESTINATION share/applications)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dnd-project.png"
        DESTINATION share/icons/hicolor/256x256/apps
        RENAME dnd-project.png)
endif()

if(UNIX AND NOT APPLE)
    # Статическая линковка C++-рантайма повышает переносимость Linux-артефакта между дистрибутивами.
    target_link_options(dnd_project PRIVATE -static-libstdc++ -static-libgcc)
endif()

target_link_libraries(dnd_project PRIVATE
    dnd_core
    sfml-graphics
    sfml-window
    sfml-system
    ImGui-SFML::ImGui-SFML)

if(APPLE)
    set(DND_ASSETS_DEST "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/Resources/assets")
else()
    set(DND_ASSETS_DEST "$<TARGET_FILE_DIR:dnd_project>/assets")
endif()

add_custom_command(TARGET dnd_project POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${DND_ASSETS_DEST}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "${DND_ASSETS_DEST}"
    VERBATIM)

if(APPLE)
    find_program(DND_CODESIGN codesign)

    # SFML 2.6.x на macOS по умолчанию линкует динамический freetype.framework
    # с install_name = @rpath/../Frameworks/freetype.framework/Versions/A/freetype.
    # Копируем его внутрь .app-бандла, чтобы артефакт запускался на любом Mac.
    set(DND_FREETYPE_FRAMEWORK "${SFML_SOURCE_DIR}/extlibs/libs-osx/Frameworks/freetype.framework")
    if(EXISTS "${DND_FREETYPE_FRAMEWORK}" AND NOT SFML_USE_SYSTEM_DEPS)
        add_custom_command(TARGET dnd_project POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/Frameworks"
            COMMAND ${CMAKE_COMMAND} -E remove_directory "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/Frameworks/freetype.framework"
            COMMAND ditto "${DND_FREETYPE_FRAMEWORK}" "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/Frameworks/freetype.framework")
        if(DND_CODESIGN)
            add_custom_command(TARGET dnd_project POST_BUILD
                COMMAND "${DND_CODESIGN}" --force --sign - "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/Frameworks/freetype.framework")
        endif()
    endif()

    foreach(_dnd_dep IN ITEMS ImGui-SFML sfml-graphics sfml-window sfml-system nfd)
        if(TARGET ${_dnd_dep})
            get_target_property(_dnd_dep_type ${_dnd_dep} TYPE)
            if(_dnd_dep_type STREQUAL "SHARED_LIBRARY")
                add_custom_command(TARGET dnd_project POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                            "$<TARGET_FILE:${_dnd_dep}>"
                            "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/MacOS/$<TARGET_SONAME_FILE_NAME:${_dnd_dep}>")
                if(DND_CODESIGN)
                    add_custom_command(TARGET dnd_project POST_BUILD
                        COMMAND "${DND_CODESIGN}" --force --sign -
                                "$<TARGET_BUNDLE_CONTENT_DIR:dnd_project>/MacOS/$<TARGET_SONAME_FILE_NAME:${_dnd_dep}>")
                endif()
            endif()
        endif()
    endforeach()

    if(DND_CODESIGN)
        # Ad-hoc подпись после сборки бандла (freetype + ассеты), иначе Gatekeeper считает .app повреждённым.
        add_custom_command(TARGET dnd_project POST_BUILD
            COMMAND "${DND_CODESIGN}" --force --sign - "$<TARGET_BUNDLE_DIR:dnd_project>")
    endif()
endif()

# Юнит-тесты (Catch2): cmake -DDND_BUILD_TESTS=ON ..
option(DND_BUILD_TESTS "Build unit tests" OFF)
if(DND_BUILD_TESTS)
    find_package(Catch2 3 QUIET)
    if(NOT Catch2_FOUND)
        FetchContent_Declare(Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG        v3.5.4
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(Catch2)
    endif()

    enable_testing()
    file(GLOB DND_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
    add_executable(dnd_tests ${DND_TEST_SOURCES})
    target_link_libraries(dnd_tests PRIVATE dnd_core Catch2::Catch2WithMain)

    include(CTest)
    include(Catch)
    catch_discover_tests(dnd_tests)
endif()
