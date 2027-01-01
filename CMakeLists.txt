cmake_minimum_required(VERSION 3.16)
project(KieselIDE LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(glfw3 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(CURL REQUIRED)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONC REQUIRED IMPORTED_TARGET json-c)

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
        src/ai/OllamaClient.cpp
        src/ai/QuartzKnowledgeClient.cpp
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

# ----------------------------------------------------
# Quartz Validator (minimal standalone compiler subset)
# ----------------------------------------------------

set(KIESEL_VALIDATOR_ROOT
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/KieselValidator
)

add_executable(KieselValidator
        ${KIESEL_VALIDATOR_ROOT}/tools/KieselValidator.cpp

        ${KIESEL_VALIDATOR_ROOT}/src/core/CompilationContext.cpp
        ${KIESEL_VALIDATOR_ROOT}/src/core/SourceManager.cpp

        ${KIESEL_VALIDATOR_ROOT}/src/diagnostics/DiagnosticEngine.cpp

        ${KIESEL_VALIDATOR_ROOT}/src/quartz/TokenKind.cpp
        ${KIESEL_VALIDATOR_ROOT}/src/quartz/QuartzLexer.cpp
        ${KIESEL_VALIDATOR_ROOT}/src/quartz/Parser.cpp
        ${KIESEL_VALIDATOR_ROOT}/src/quartz/SemanticAnalyzer.cpp
        ${KIESEL_VALIDATOR_ROOT}/src/quartz/SymbolTable.cpp
        ${KIESEL_VALIDATOR_ROOT}/src/quartz/MacrostepAssignmentAnalyzer.cpp
)

target_include_directories(KieselValidator PRIVATE
        ${KIESEL_VALIDATOR_ROOT}/include
)

target_compile_features(KieselValidator PRIVATE cxx_std_17)

# Ensure the validator is built whenever the IDE is built.
add_dependencies(KieselIDE KieselValidator)

target_compile_definitions(KieselIDE PRIVATE
        KIESEL_VALIDATOR_EXECUTABLE="$<TARGET_FILE:KieselValidator>"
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

target_link_libraries(KieselIDE PRIVATE
        glfw
        OpenGL::GL
        CURL::libcurl
        PkgConfig::JSONC
)

if (APPLE)
    target_sources(KieselIDE PRIVATE src/MacIcon.mm)
    target_link_libraries(KieselIDE PRIVATE "-framework Cocoa")
    target_link_libraries(KieselIDE PRIVATE "-framework AudioToolbox")
endif ()

# ----------------------------------------------------
# KieselIDE Project Integrity Utility
# ----------------------------------------------------

add_executable(KieselIntegrity
        tools/ProjectIntegrity.cpp
)

target_compile_features(KieselIntegrity PRIVATE cxx_std_17)

add_custom_target(KieselIntegrityEnrollment
        COMMAND
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/initialize-integrity.sh"
        "$<TARGET_FILE:KieselIntegrity>"
        DEPENDS KieselIntegrity
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Checking or enrolling the KieselIDE integrity baseline"
        VERBATIM
)

# ----------------------------------------------------
# MQrz Compiler Tests
# ----------------------------------------------------

enable_testing()

add_executable(MqrzCompilerTest
        tests/mqrz/CompilerTest.cpp
)

target_include_directories(MqrzCompilerTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzCompilerTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzCompilerTest
        COMMAND MqrzCompilerTest
)

# ----------------------------------------------------
# MQrz Bytecode Format Tests
# ----------------------------------------------------

add_executable(MqrzBytecodeFormatTest
        tests/mqrz/BytecodeFormatTest.cpp
)

target_include_directories(MqrzBytecodeFormatTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzBytecodeFormatTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzBytecodeFormatTest
        COMMAND MqrzBytecodeFormatTest
)

# ----------------------------------------------------
# MQrz Lexer Tests
# ----------------------------------------------------

add_executable(MqrzLexerTest
        tests/mqrz/LexerTest.cpp
)

target_include_directories(MqrzLexerTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzLexerTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzLexerTest
        COMMAND MqrzLexerTest
)


# ----------------------------------------------------
# MQrz Compiler Diagnostics Tests
# ----------------------------------------------------

add_executable(MqrzCompilerDiagnosticsTest
        tests/mqrz/CompilerDiagnosticsTest.cpp
)

target_include_directories(MqrzCompilerDiagnosticsTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzCompilerDiagnosticsTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzCompilerDiagnosticsTest
        COMMAND MqrzCompilerDiagnosticsTest
)


# ----------------------------------------------------
# MQrz Bytecode Boundary Tests
# ----------------------------------------------------

add_executable(MqrzBytecodeBoundaryTest
        tests/mqrz/BytecodeBoundaryTest.cpp
)

target_include_directories(MqrzBytecodeBoundaryTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzBytecodeBoundaryTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzBytecodeBoundaryTest
        COMMAND MqrzBytecodeBoundaryTest
)

# ----------------------------------------------------
# MQrz KDP Protocol Tests
# ----------------------------------------------------

add_executable(MqrzKdpProtocolTest
        tests/mqrz/KdpProtocolTest.cpp
)

target_include_directories(MqrzKdpProtocolTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzKdpProtocolTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzKdpProtocolTest
        COMMAND MqrzKdpProtocolTest
)

# ----------------------------------------------------
# MQrz Serial Port Tests
# ----------------------------------------------------

add_executable(MqrzSerialPortTest
        tests/mqrz/SerialPortTest.cpp
)

target_include_directories(MqrzSerialPortTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzSerialPortTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzSerialPortTest
        COMMAND MqrzSerialPortTest
)

# ----------------------------------------------------
# MQrz KDP Session Tests
# ----------------------------------------------------
add_executable(MqrzKdpSessionTest
        tests/mqrz/KdpSessionTest.cpp
)

target_include_directories(MqrzKdpSessionTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzKdpSessionTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzKdpSessionTest
        COMMAND MqrzKdpSessionTest
)

# ----------------------------------------------------
# MQrz KDP UI Controller Tests
# ----------------------------------------------------
add_executable(MqrzKdpUiControllerTest
        tests/mqrz/KdpUiControllerTest.cpp
)

target_include_directories(MqrzKdpUiControllerTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(MqrzKdpUiControllerTest PRIVATE cxx_std_17)

add_test(
        NAME MqrzKdpUiControllerTest
        COMMAND MqrzKdpUiControllerTest
)

# ----------------------------------------------------
# Ollama AI Client Tests
# ----------------------------------------------------

add_executable(OllamaClientTest
        tests/ai/OllamaClientTest.cpp
        src/ai/OllamaClient.cpp
)

target_include_directories(OllamaClientTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(OllamaClientTest PRIVATE cxx_std_17)

target_link_libraries(OllamaClientTest PRIVATE
        CURL::libcurl
        PkgConfig::JSONC
)

add_test(
        NAME OllamaClientTest
        COMMAND OllamaClientTest
)

# ----------------------------------------------------
# Quartz Knowledge Retrieval Client Tests
# ----------------------------------------------------

add_executable(QuartzKnowledgeClientTest
        tests/ai/QuartzKnowledgeClientTest.cpp
        src/ai/QuartzKnowledgeClient.cpp
)

target_include_directories(QuartzKnowledgeClientTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(QuartzKnowledgeClientTest PRIVATE cxx_std_17)

target_link_libraries(QuartzKnowledgeClientTest PRIVATE
        PkgConfig::JSONC
)

add_test(
        NAME QuartzKnowledgeClientTest
        COMMAND QuartzKnowledgeClientTest
)

# ----------------------------------------------------
# MQrz Master Test Suite
# ----------------------------------------------------

add_executable(MasterTest
        tests/MasterTest.cpp
)

target_compile_features(MasterTest PRIVATE cxx_std_17)

add_dependencies(MasterTest
        MqrzCompilerTest
        MqrzBytecodeFormatTest
        MqrzLexerTest
        MqrzCompilerDiagnosticsTest
        MqrzBytecodeBoundaryTest
        MqrzKdpProtocolTest
        MqrzSerialPortTest
        MqrzKdpSessionTest
        MqrzKdpUiControllerTest
        OllamaClientTest
)

add_test(
        NAME MqrzMasterTest
        COMMAND MasterTest
)

# ----------------------------------------------------
# Run MQrz tests as part of IDE startup
# ----------------------------------------------------

add_dependencies(KieselIDE
        MasterTest
        KieselIntegrityEnrollment
)

target_compile_definitions(KieselIDE PRIVATE
        KIESEL_MASTER_TEST_EXECUTABLE="$<TARGET_FILE:MasterTest>"
        KIESEL_INTEGRITY_EXECUTABLE="$<TARGET_FILE:KieselIntegrity>"
        KIESEL_PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}"
)