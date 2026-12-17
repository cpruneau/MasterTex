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
qt_generate_deploy_app_script(
    TARGET MasterTex
    OUTPUT_SCRIPT mastertex_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${mastertex_deploy_script})
