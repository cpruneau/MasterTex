cmake_minimum_required(VERSION 3.19)
project(MasterTex VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets)

set(SOURCES
    src/main.cpp
    src/DocumentManager.cpp
    src/Project.cpp
    src/LatexHighlighter.cpp
    src/CodeEditor.cpp
    src/StructurePanel.cpp
    src/SymbolPanel.cpp
    src/Wizards.cpp
    src/Preferences.cpp
    src/PreferencesDialog.cpp
    src/Shortcuts.cpp
    src/MainWindow.cpp
    src/MainWindowMenus.cpp
    src/FindBar.cpp
    src/Dialogs.cpp
    src/Restructure.cpp
    src/RestructureDialog.cpp
    src/MissingFileDialog.cpp
    src/BookTools.cpp
    src/BookToolsUi.cpp
    src/LatexCommands.cpp
    src/InlineChecks.cpp
    src/MathPreview.cpp
    src/Spelling.cpp
    src/Thesaurus.cpp
    src/Vcs.cpp
    src/Review.cpp
    src/ReviewPane.cpp
)

set(HEADERS
    src/DocumentManager.h
    src/Project.h
    src/LatexHighlighter.h
    src/CodeEditor.h
    src/StructurePanel.h
    src/SymbolPanel.h
    src/Wizards.h
    src/Preferences.h
    src/PreferencesDialog.h
    src/Shortcuts.h
    src/MainWindow.h
    src/FindBar.h
    src/Dialogs.h
    src/Restructure.h
    src/RestructureDialog.h
    src/BookTools.h
    src/BookToolsUi.h
    src/LatexCommands.h
    src/InlineChecks.h
    src/MathPreview.h
    src/Spelling.h
    src/Thesaurus.h
    src/Vcs.h
    src/Review.h
    src/ReviewPane.h
)

if(APPLE)
    # Spell checking with the macOS spell checker (NSSpellChecker) is Objective-C++.
    # It is compiled by the C++ compiler in Objective-C++ mode rather than with
    # enable_language(OBJCXX), which needs a separate compiler check that fails in
    # build folders configured without the macOS SDK path.
    list(APPEND SOURCES src/Spelling_mac.mm)
    set_source_files_properties(src/Spelling_mac.mm PROPERTIES
        LANGUAGE CXX
        COMPILE_OPTIONS "-xobjective-c++")
endif()

if(APPLE)
    set(MACOSX_BUNDLE_BUNDLE_NAME "MasterTex")
    set(MACOSX_BUNDLE_GUI_IDENTIFIER "org.mastertex.MasterTex")
    set(MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
    set(MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
    # App icon (Dock, Finder): copied into MasterTex.app/Contents/Resources
    set(MACOSX_BUNDLE_ICON_FILE MasterTex.icns)
    set(MASTERTEX_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/logo/MasterTex.icns)
    set_source_files_properties(${MASTERTEX_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    add_executable(MasterTex MACOSX_BUNDLE ${SOURCES} ${HEADERS} ${MASTERTEX_ICON})
else()
    add_executable(MasterTex ${SOURCES} ${HEADERS})
endif()

target_link_libraries(MasterTex PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
if(APPLE)
    # Keychain (passwords and API keys from the Preferences)
    target_link_libraries(MasterTex PRIVATE "-framework Security" "-framework CoreFoundation")
    # Spell checker (NSSpellChecker)
    target_link_libraries(MasterTex PRIVATE "-framework AppKit")
endif()

if(APPLE)
    # When installed into dist/, the app must find the Qt frameworks that
    # macdeployqt copies into MasterTex.app/Contents/Frameworks. Without this
    # rpath the installed executable has none, macdeployqt reports
    # "Cannot resolve rpath @rpath/QtCore..." and the app fails to launch.
    set_target_properties(MasterTex PROPERTIES
        INSTALL_RPATH "@executable_path/../Frameworks")
endif()

# Built-in PDF pane with SyncTeX. Needs the "Qt PDF" module (Qt Maintenance Tool:
# Qt 6.x > Additional Libraries > Qt PDF). Without it, PDFs open in the system viewer.
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Pdf)
if(Qt6Pdf_FOUND)
    target_sources(MasterTex PRIVATE src/PdfViewer.cpp src/PdfViewer.h)
    target_link_libraries(MasterTex PRIVATE Qt6::Pdf)
    target_compile_definitions(MasterTex PRIVATE MASTERTEX_HAS_PDF)
    message(STATUS "MasterTex: built-in PDF pane enabled (Qt PDF found)")
else()
    message(WARNING "MasterTex: Qt PDF not found — the built-in PDF pane is disabled. "
                    "Install it with the Qt Maintenance Tool (Additional Libraries > Qt PDF).")
endif()

# ---------------------------------------------------------------------------
# Licences of the libraries used (Help > Third-Party Licenses). They are built
# into the program, and deploy.sh also puts them in the app and in the .dmg.
set(LICENSE_DIR ${CMAKE_CURRENT_BINARY_DIR}/licenses)
configure_file(licenses/NOTICES.txt.in ${LICENSE_DIR}/NOTICES.txt @ONLY)
set(LICENSE_FILES ${LICENSE_DIR}/NOTICES.txt)
foreach(name LGPL-3.0.txt GPL-3.0.txt Rust-libraries.txt)
    configure_file(licenses/${name} ${LICENSE_DIR}/${name} COPYONLY)
    list(APPEND LICENSE_FILES ${LICENSE_DIR}/${name})
endforeach()
qt_add_resources(MasterTex "licenses" PREFIX "/licenses" BASE ${LICENSE_DIR} FILES ${LICENSE_FILES})

# ---------------------------------------------------------------------------
# Live collaboration (Collaborate menu, mastertex-hub). Needs Qt Network and
# Rust's cargo (https://rustup.rs) to build Yrs, the CRDT that merges edits.
# Without them MasterTex builds without live collaboration.
find_program(CARGO_EXECUTABLE cargo HINTS "$ENV{HOME}/.cargo/bin")
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Network)
if(CARGO_EXECUTABLE AND Qt6Network_FOUND)
    set(YRS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/yrs)
    set(YRS_TARGET_DIR ${CMAKE_CURRENT_BINARY_DIR}/yrs)
    set(YRS_LIB ${YRS_TARGET_DIR}/release/${CMAKE_STATIC_LIBRARY_PREFIX}yrs${CMAKE_STATIC_LIBRARY_SUFFIX})
    file(GLOB YRS_SOURCES ${YRS_DIR}/src/*.rs)
    add_custom_command(OUTPUT ${YRS_LIB}
        COMMAND ${CARGO_EXECUTABLE} build --release --lib --manifest-path ${YRS_DIR}/Cargo.toml --target-dir ${YRS_TARGET_DIR}
        DEPENDS ${YRS_DIR}/Cargo.toml ${YRS_DIR}/Cargo.lock ${YRS_SOURCES}
        COMMENT "Building Yrs (Rust) for live collaboration"
        VERBATIM)
    add_custom_target(yrs_build DEPENDS ${YRS_LIB})
    add_library(yrs STATIC IMPORTED)
    set_target_properties(yrs PROPERTIES
        IMPORTED_LOCATION ${YRS_LIB}
        INTERFACE_INCLUDE_DIRECTORIES ${YRS_DIR}/include)
    add_dependencies(yrs yrs_build)
    if(APPLE)
        set_property(TARGET yrs PROPERTY INTERFACE_LINK_LIBRARIES
            "-framework CoreFoundation" "-framework Security" "-framework SystemConfiguration" iconv)
    elseif(UNIX)
        set_property(TARGET yrs PROPERTY INTERFACE_LINK_LIBRARIES pthread dl m)
    endif()

    # The merging engine and the hub (no widgets): shared by MasterTex and mastertex-hub.
    add_library(mastertex_live STATIC src/LiveDoc.cpp src/LiveDoc.h src/LiveHub.cpp src/LiveHub.h src/LiveProtocol.h)
    target_link_libraries(mastertex_live PUBLIC Qt6::Core Qt6::Network yrs)

    target_sources(MasterTex PRIVATE src/LiveSession.cpp src/LiveSession.h)
    target_link_libraries(MasterTex PRIVATE mastertex_live)
    target_compile_definitions(MasterTex PRIVATE MASTERTEX_HAS_LIVE)

    # The always-on hub for a server: mastertex-hub --project <folder>
    add_executable(mastertex-hub src/HubMain.cpp)
    target_link_libraries(mastertex-hub PRIVATE mastertex_live)
    message(STATUS "MasterTex: live collaboration enabled (cargo: ${CARGO_EXECUTABLE})")
else()
    message(WARNING "MasterTex: live collaboration disabled. It needs Rust's cargo (install with "
                    "\"curl https://sh.rustup.rs -sSf | sh\") and Qt Network.")
endif()

# ---------------------------------------------------------------------------
# Bundling: `cmake --install build --prefix dist` copies MasterTex.app into dist/
# and puts the Qt frameworks and plugins it needs inside the bundle
# (Contents/Frameworks, Contents/PlugIns), so it runs on a Mac without Qt.
# Uses Qt's own deployment support (macdeployqt on macOS). See deploy.sh.
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS MasterTex
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
if(NOT APPLE)
    install(FILES ${LICENSE_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/mastertex/licenses)
endif()
# Qt 6.5 renamed this option; Qt 6.4 (Ubuntu 24.04's packages) only knows the old name.
if(Qt6_VERSION VERSION_LESS 6.5)
    set(MASTERTEX_DEPLOY_OUTPUT FILENAME_VARIABLE)
else()
    set(MASTERTEX_DEPLOY_OUTPUT OUTPUT_SCRIPT)
endif()
qt_generate_deploy_app_script(
    TARGET MasterTex
    ${MASTERTEX_DEPLOY_OUTPUT} mastertex_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${mastertex_deploy_script})

# Tests (off by default): cmake -DMASTERTEX_TESTS=ON …, then run build/livetest
option(MASTERTEX_TESTS "Build the test programs" OFF)
if(MASTERTEX_TESTS AND TARGET mastertex_live)
    add_executable(livetest tests/livetest.cpp src/LiveSession.cpp src/DocumentManager.cpp src/Review.cpp src/Preferences.cpp)
    target_include_directories(livetest PRIVATE src)
    target_link_libraries(livetest PRIVATE mastertex_live Qt6::Widgets)
    target_compile_definitions(livetest PRIVATE MASTERTEX_HAS_LIVE)
    if(APPLE)
        set_target_properties(livetest PROPERTIES MACOSX_BUNDLE FALSE)
    endif()
endif()
