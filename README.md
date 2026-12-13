# Kiesel IDE

**A native development environment for Quartz, AIFS, and hardware-oriented system simulation.**

Kiesel IDE is a C++ desktop application designed to make working with Quartz and Averest-based systems more accessible. It combines a code editor, toolchain integration, workspace management, and a native simulation engine in one development environment.

Unlike a conventional editor that simply invokes external tools, Kiesel includes its own AIFS interpreter, allowing it to parse generated AIFS representations, evaluate expressions, execute state transitions, and produce simulation traces independently of Averest's simulation engine.

---

## Features

### Code Editor
- Syntax-oriented code editing environment.
- Integrated workspace and file management.
- Direct access to the active Quartz source file.
- Keyboard-driven development workflow.
- Integrated compilation and simulation controls.

### Averest Toolchain Integration
- Compile Quartz (`.qrz`) source files into AIFS.
- Integrate the Averest executable into the development workflow.
- Capture compilation output and errors.
- Manage generated intermediate files.

### Native Kiesel Simulation Engine

Kiesel includes an independent AIFS interpreter implemented in C++.

The interpreter currently supports:

- AIFS XML parsing.
- Boolean and integer variables.
- Local variables, labels, and abbreviation declarations.
- Boolean and integer constants.
- Arithmetic operations.
- Boolean operations and negation.
- Integer comparisons.
- Conditional control flow.
- Abbreviation evaluation.
- Synchronous next-state assignments.
- Execution trace generation.
- Variable-change tracking.

The simulator evaluates the generated AIFS representation itself. Averest is used for Quartz compilation, not for executing the simulation.

### Simulation Debugger

Kiesel provides a graphical interface for inspecting recorded simulation results.

Current functionality includes:
- Execution frame navigation.
- Previous and next frame controls.
- First and last frame navigation.
- Timeline slider.
- Variable-value inspection.
- Changed-variable highlighting.
- Simulation output and logging.

---

## Architecture

Kiesel follows a compilation-and-interpretation architecture.

```text
             QUARTZ SOURCE
                 (.qrz)
                   |
                   v
          AVERest TOOLCHAIN
           Quartz Compiler
                   |
                   v
       AIFS INTERMEDIATE FORMAT
                 (.aifs)
                   |
                   v
        KIESEL NATIVE INTERPRETER
            AIFSSimulator.cpp
                   |
          +--------+--------+
          |                 |
          v                 v
    STATE TRANSITIONS   EXECUTION TRACE
          |                 |
          +--------+--------+
                   |
                   v
         KIESEL DEBUGGER UI
```

The responsibilities are deliberately separated:

| Component | Responsibility |
|---|---|
| Quartz | Source language |
| Averest | Quartz-to-AIFS compilation |
| AIFS | Intermediate representation |
| AIFSSimulator | Native interpretation and simulation |
| Kiesel IDE | Editing, execution control, inspection, and debugging |

This architecture allows the simulator to evolve independently of the external compiler.

---

## Technology Stack

| Technology | Purpose |
|---|---|
| C++17 | Core application and simulation engine |
| Dear ImGui | Graphical user interface |
| GLFW | Window and input management |
| OpenGL | Rendering |
| ImGuiColorTextEdit | Code editor |
| CMake | Build configuration |
| Averest | Quartz compilation and AIFS generation |

---

## Project Structure

```text
KieselIDE/
│
├── CMakeLists.txt
│
├── src/
│   ├── main.cpp
│   ├── AppState.hpp
│   ├── Toolchain.hpp
│   ├── SimulationController.hpp
│   │
│   ├── simulator/
│   │   ├── AIFSSimulator.hpp
│   │   └── AIFSSimulator.cpp
│   │
│   ├── ui/
│   │   ├── ToolbarPanel.hpp
│   │   ├── ConsolePanel.hpp
│   │   └── ...
│   │
│   └── ...
│
└── third_party/
    └── imgui/
```

---

## Requirements

- C++17-compatible compiler.
- CMake 3.16 or newer.
- GLFW 3.
- OpenGL.
- Dear ImGui.
- ImGuiColorTextEdit.
- Averest executable for Quartz compilation.

The native AIFS interpreter is implemented in C++ and does not require Averest's simulation engine.

---

## Building

### 1. Clone the repository

```bash
git clone https://github.com/YOUR_USERNAME/KieselIDE.git
cd KieselIDE
```

### 2. Configure the project

```bash
cmake -S . -B build
```

### 3. Build

```bash
cmake --build build -j8
```

### 4. Run

Launch the generated executable from the build directory.

> **Note:** GLFW, OpenGL, and the required Dear ImGui sources must be available to the build configuration. Averest must also be installed and accessible through the configured toolchain path to compile Quartz programs.

---

## Using Kiesel

1. Open Kiesel IDE.
2. Open or create a Quartz source file.
3. Write your Quartz program.
4. Compile the source into AIFS.
5. Press **F5** or use the Simulate toolbar action.
6. Inspect the generated execution trace in the simulation debugger.

Kiesel compiles the Quartz source through Averest and then executes the resulting AIFS using its own native interpreter.

---

## Development Roadmap

The following are planned development directions, not claims about existing functionality.

- [x] C++ desktop IDE foundation.
- [x] Quartz compilation integration.
- [x] Native AIFS XML parser.
- [x] Native Boolean and integer expression evaluation.
- [x] AIFS abbreviation evaluation.
- [x] Native state-transition simulation.
- [x] Execution trace generation.
- [x] Simulation frame navigation.
- [x] Variable-change inspection.
- [ ] Transition inspector.
- [ ] Variable watch panel.
- [ ] Conditional breakpoints.
- [ ] Signal timeline visualization.
- [ ] Step-level execution controls.
- [ ] Expanded AIFS language coverage.
- [ ] Automated simulator conformance tests.

---

## Design Philosophy

Kiesel is built around a simple idea:

**A development environment should understand the systems it helps develop.**

Rather than relying entirely on external applications for simulation and inspection, Kiesel aims to provide its own execution infrastructure, debugging tools, and visual representation of system behaviour.

The long-term goal is to create a cohesive environment for developing, executing, and understanding reactive and embedded systems.

---

## Status

Kiesel IDE is under active development.

The native AIFS interpreter and basic simulation debugger are operational. AIFS language coverage and simulation semantics are still being expanded and validated.

Contributions, suggestions, and technical feedback are welcome.

---

**Kiesel IDE**  
*Built with C++17. Designed for understanding systems.*
