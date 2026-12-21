cmake_minimum_required(VERSION 3.16)
project(KieselIDE LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(glfw3 REQUIRED)
find_package(OpenGL REQUIRED)

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
set(TEXTEDIT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ImGuiColorTextEdit)

set(IMGUI_SOURCES
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
        ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
        src/CodeFormatter.hpp
        src/AIFSLanguage.hpp
        src/LogLanguage.hpp
        src/TerminalPanel.hpp
        src/ProblemsPanel.hpp
)

add_executable(KieselIDE
        src/main.cpp
        src/AppIcon.hpp
        src/AppState.hpp
        src/FileManager.hpp
        src/KieselLang.hpp
        src/Toolchain.hpp
        src/simulator/AIFSSimulator.hpp
        src/simulator/AIFSSimulator.cpp
        src/ui/ToolbarPanel.hpp
        src/ui/WorkspacePanel.hpp
        src/ui/EditorPanel.hpp
        src/ui/ConsolePanel.hpp
        ${IMGUI_SOURCES}
        ${TEXTEDIT_DIR}/TextEditor.cpp
        src/SimulationController.hpp
        src/ui/AIFSVisualizerPanel.hpp
)

# Copy application assets beside the executable
add_custom_command(TARGET KieselIDE POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:KieselIDE>/assets"
)

target_include_directories(KieselIDE PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
        ${IMGUI_DIR}
        ${IMGUI_DIR}/backends
        ${TEXTEDIT_DIR}
)

target_link_libraries(KieselIDE PRIVATE glfw OpenGL::GL)

if (APPLE)
    target_sources(KieselIDE PRIVATE src/MacIcon.mm)
    target_link_libraries(KieselIDE PRIVATE "-framework Cocoa")
    target_link_libraries(KieselIDE PRIVATE "-framework AudioToolbox")
endif ()