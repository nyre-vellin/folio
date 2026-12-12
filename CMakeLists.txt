cmake_minimum_required(VERSION 3.22)

project(folio
    VERSION 0.7.0
    DESCRIPTION "Offline-first Notion-style C++20 and Qt 6 personal knowledge management desktop app"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Concurrent)
find_package(SQLite3 REQUIRED)

if(TARGET SQLite3::SQLite3)
    set(FOLIO_SQLITE_TARGET SQLite3::SQLite3)
else()
    set(FOLIO_SQLITE_TARGET SQLite::SQLite3)
endif()

include(CheckIPOSupported)
include(FetchContent)
include(GNUInstallDirs)

# ---------------------------------------------------------------------------
# md4c-html (system package on Fedora or automatic FetchContent fallback)
# ---------------------------------------------------------------------------
set(FOLIO_MD4C_TARGET "")

find_package(md4c CONFIG QUIET)
if(TARGET md4c::md4c-html)
    set(FOLIO_MD4C_TARGET md4c::md4c-html)
    message(STATUS "Using system md4c via CMake package (md4c::md4c-html)")
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MD4C_HTML QUIET IMPORTED_TARGET md4c-html)
        if(TARGET PkgConfig::MD4C_HTML)
            set(FOLIO_MD4C_TARGET PkgConfig::MD4C_HTML)
            message(STATUS "Using system md4c-html via pkg-config")
        endif()
    endif()
endif()

if(NOT FOLIO_MD4C_TARGET)
    message(STATUS "System md4c-html not found; fetching mity/md4c via FetchContent")
    set(BUILD_MD2HTML_EXECUTABLE OFF CACHE BOOL "Disable md2html CLI tool" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build md4c as a static library" FORCE)
    FetchContent_Declare(
        md4c
        GIT_REPOSITORY https://github.com/mity/md4c.git
        GIT_TAG release-0.5.2
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(md4c)

    if(TARGET md4c::md4c-html)
        set(FOLIO_MD4C_TARGET md4c::md4c-html)
    elseif(TARGET md4c-html)
        add_library(md4c::md4c-html ALIAS md4c-html)
        set(FOLIO_MD4C_TARGET md4c::md4c-html)
    else()
        message(FATAL_ERROR "Failed to configure md4c-html target from FetchContent")
    endif()
endif()

# ---------------------------------------------------------------------------
# OpenXLSX (FetchContent with tests, samples, docs, and benchmarks disabled)
# ---------------------------------------------------------------------------
set(OPENXLSX_BUILD_TESTS OFF CACHE BOOL "Disable OpenXLSX tests" FORCE)
set(OPENXLSX_BUILD_SAMPLES OFF CACHE BOOL "Disable OpenXLSX samples" FORCE)
set(OPENXLSX_BUILD_DOCS OFF CACHE BOOL "Disable OpenXLSX docs" FORCE)
set(OPENXLSX_CREATE_DOCS OFF CACHE BOOL "Disable OpenXLSX Doxygen docs" FORCE)
set(OPENXLSX_BUILD_BENCHMARKS OFF CACHE BOOL "Disable OpenXLSX benchmarks" FORCE)

FetchContent_Declare(
    OpenXLSX
    GIT_REPOSITORY https://github.com/troldal/OpenXLSX.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(OpenXLSX)

if(TARGET OpenXLSX::OpenXLSX)
    set(FOLIO_OPENXLSX_TARGET OpenXLSX::OpenXLSX)
elseif(TARGET OpenXLSX)
    set(FOLIO_OPENXLSX_TARGET OpenXLSX)
else()
    message(FATAL_ERROR "Failed to configure OpenXLSX target from FetchContent")
endif()

# ---------------------------------------------------------------------------
# Folio Desktop Application Target
# ---------------------------------------------------------------------------
add_library(folio_core STATIC
    src/UiUtils.h
    src/UiUtils.cpp
    src/NotionTheme.h
    src/NotionTheme.cpp
    src/NotionIcons.h
    src/NotionIcons.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/VaultSidebar.h
    src/VaultSidebar.cpp
    src/PageMetadata.h
    src/PageMetadata.cpp
    src/PageHeaderWidget.h
    src/PageHeaderWidget.cpp
    src/PageOptionsPopover.h
    src/PageOptionsPopover.cpp
    src/SlashCommandMenu.h
    src/SlashCommandMenu.cpp
    src/WikilinkMenu.h
    src/WikilinkMenu.cpp
    src/TrashDialog.h
    src/TrashDialog.cpp
    src/MarkdownHighlighter.h
    src/MarkdownHighlighter.cpp
    src/MarkdownRenderer.h
    src/MarkdownRenderer.cpp
    src/FindReplaceBar.h
    src/FindReplaceBar.cpp
    src/VaultIndex.h
    src/VaultIndex.cpp
    src/QuickSwitcherDialog.h
    src/QuickSwitcherDialog.cpp
    src/BacklinksPanel.h
    src/BacklinksPanel.cpp
    src/TemplateManager.h
    src/TemplateManager.cpp
    src/FormulaEvaluator.h
    src/FormulaEvaluator.cpp
    src/SheetIO.h
    src/SheetIO.cpp
    src/SheetUndoCommands.h
    src/SheetUndoCommands.cpp
    src/SheetModel.h
    src/SheetModel.cpp
    src/SheetCellDelegate.h
    src/SheetCellDelegate.cpp
    src/CardDetailDialog.h
    src/CardDetailDialog.cpp
    src/KanbanView.h
    src/KanbanView.cpp
    src/GalleryView.h
    src/GalleryView.cpp
    src/SheetWidget.h
    src/SheetWidget.cpp
)

target_include_directories(folio_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(folio_core
    PUBLIC
        Qt6::Widgets
        Qt6::Concurrent
        ${FOLIO_SQLITE_TARGET}
        ${FOLIO_MD4C_TARGET}
        ${FOLIO_OPENXLSX_TARGET}
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(folio_core PUBLIC
        -Wall
        -Wextra
        -Wpedantic
        $<$<CONFIG:Release>:-O3>
    )
endif()

add_executable(folio
    src/main.cpp
    resources/resources.qrc
)

target_link_libraries(folio
    PRIVATE
        folio_core
)

check_ipo_supported(RESULT FOLIO_IPO_SUPPORTED OUTPUT FOLIO_IPO_ERROR)
if(FOLIO_IPO_SUPPORTED)
    set_property(TARGET folio PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    message(STATUS "LTO (IPO) enabled for Release builds")
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.2 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND)
        function(folio_add_test test_name test_src)
            add_executable(${test_name} ${test_src})
            target_link_libraries(${test_name} PRIVATE folio_core Qt6::Test)
            add_test(NAME ${test_name} COMMAND ${test_name})
            set_tests_properties(${test_name} PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
            )
        endfunction()

        folio_add_test(test_formula_and_sheet tests/test_formula_and_sheet.cpp)
        folio_add_test(test_metadata_and_io tests/test_metadata_and_io.cpp)
        folio_add_test(test_vault_and_markdown tests/test_vault_and_markdown.cpp)
    else()
        message(STATUS "Qt6::Test not found; skipping unit tests")
    endif()
endif()

# ---------------------------------------------------------------------------
# Linux Desktop Installation Rules (works with ~/.local or /usr)
# ---------------------------------------------------------------------------
install(TARGETS folio
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES data/folio.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES resources/app_icon.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME folio.svg
)

# ---------------------------------------------------------------------------
# CPack RPM Packaging for Fedora Linux
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "folio")
set(CPACK_PACKAGE_VENDOR "FolioPKM")
set(CPACK_PACKAGE_CONTACT "FolioPKM <folio@local>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Offline-first C++20 and Qt 6 personal knowledge manager")
set(CPACK_PACKAGE_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH ${PROJECT_VERSION_PATCH})
set(CPACK_GENERATOR "RPM")
set(CPACK_RPM_PACKAGE_RELEASE "1")
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Productivity")
set(CPACK_RPM_PACKAGE_REQUIRES "qt6-qtbase-gui, qt6-qtsvg, qt6-qtwayland, sqlite-libs")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications
    /usr/share/icons
    /usr/share/icons/hicolor
    /usr/share/icons/hicolor/scalable
    /usr/share/icons/hicolor/scalable/apps
)

include(CPack)
