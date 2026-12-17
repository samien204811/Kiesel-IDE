# KieselIDE

Webpage: https://samien204811.github.io/Kiesel-IDE/

**An independent desktop development environment for the Quartz programming language.**

KieselIDE is a C++ desktop IDE designed to bring Quartz development, compilation, AIFS simulation, and debugging into one integrated environment.

Built with **Dear ImGui, GLFW, and OpenGL**, KieselIDE combines a dedicated Quartz source editor, workspace management, compiler integration, and a native AIFS simulation engine.

The project is part of the broader **Kiesel ecosystem**, alongside KieselCompiler, an independent compiler infrastructure being developed to progressively replace external language-processing dependencies.

---

## Overview

KieselIDE aims to provide a complete development workflow for Quartz:

```text
Quartz Source (.qrz)
       |
       v
  Compilation
       |
       v
 AIFS Representation
       |
       v
 Native AIFS Simulator
       |
       v
 Simulation Results
       |
       v
 Debugging and Inspection
```

Currently, Averest is used for Quartz-to-AIFS compilation, while KieselIDE uses its own native simulator to execute the generated AIFS representation.

The long-term objective is to make the entire workflow independently maintainable within the Kiesel ecosystem.

## Features

### Desktop Environment
- Native C++ desktop application.
- GLFW and OpenGL rendering.
- Dear ImGui interface with docking support.
- Modular application architecture.

### Quartz Editor
- Integrated source-code editor.
- Quartz language configuration and syntax highlighting.
- Source-file loading and saving.
- Dark editor theme.

### Workspace Management
- Working-directory management.
- Workspace file browsing.
- Source-file selection.
- File loading, saving, and refreshing.

### Compiler Integration
- Averest executable discovery.
- Quartz-to-AIFS compilation.
- External process integration.
- Compilation output and diagnostic capture.
- Integrated compile-and-simulate workflow.

### Native AIFS Simulation
- Native AIFS document processing.
- Simulation execution.
- State-transition tracking.
- Execution traces and simulation results.
- Simulation logging.

### Debugging Infrastructure
- Recorded simulation history.
- Foundation for time-travel debugging.
- Planned variable inspection and state-change visualization.
- Planned timeline-based execution navigation.

---

## Architecture

KieselIDE is organized around independent application subsystems.

| Component | Responsibility |
|---|---|
| Application | Window lifecycle, rendering, and initialization |
| Application State | Shared application and workflow state |
| Workspace | Project files and filesystem operations |
| Editor | Quartz source editing |
| Toolchain Integration | External compiler invocation |
| AIFS Simulator | Native model execution |
| Console | Diagnostics, logs, and execution output |
| Debugger | Simulation history and state inspection |

The application separates the graphical interface from compilation and simulation logic, allowing individual components to evolve independently.

## Technology Stack

| Technology | Purpose |
|---|---|
| C++ | Core application |
| CMake | Build system |
| GLFW | Window and input management |
| OpenGL 3.2 | Rendering |
| Dear ImGui | Graphical interface |
| ImGui TextEditor | Source editing |
| Averest | Current Quartz-to-AIFS compiler |

## Kiesel Ecosystem

KieselIDE is developed alongside **KieselCompiler**.

| Project | Responsibility |
|---|---|
| **KieselIDE** | Graphical development environment, workspace, simulation interface, and debugging |
| **KieselCompiler** | Independent Quartz frontend, AIFS frontend, semantic analysis, intermediate representations, and compilation infrastructure |

The intended architecture keeps the IDE independent of the compiler implementation. KieselCompiler will progressively provide native language-processing functionality to KieselIDE as compatibility is established.

## Development Status

| Subsystem | Status |
|---|---|
| Desktop application and docking interface | Implemented |
| Quartz editor | Implemented foundation |
| Workspace and file management | Implemented foundation |
| Averest integration | Working compilation workflow |
| Native AIFS simulator | Implemented foundation; compatibility ongoing |
| Simulation traces and logging | Implemented foundation |
| Time-travel debugger | In development |
| Variable inspector | Planned |
| AIFS explorer | Planned |
| KieselCompiler integration | Planned |
| Advanced simulation visualization | Planned |

## Roadmap

- [x] Establish the desktop application architecture.
- [x] Integrate Dear ImGui docking.
- [x] Implement the Quartz editor.
- [x] Establish workspace and file management.
- [x] Integrate the Averest compilation workflow.
- [x] Establish a native AIFS simulator.
- [ ] Expand AIFS compatibility and semantic correctness.
- [ ] Develop timeline-based simulation debugging.
- [ ] Implement variable inspection and state-change visualization.
- [ ] Build a structured AIFS explorer.
- [ ] Integrate KieselCompiler.
- [ ] Expand cross-platform support.

## Design Principles

- **Modularity:** Keep application, editor, compiler, simulator, and debugger responsibilities separate.
- **Independence:** Progressively reduce reliance on external toolchain components.
- **Correctness:** Validate language and AIFS semantics against real programs and generated representations.
- **Extensibility:** Support additional analysis, debugging, and compilation capabilities.
- **Native execution:** Make the Kiesel simulator responsible for AIFS execution.

## Project Structure

The project is organized into application, editor, workspace, toolchain, and simulation subsystems. Exact directory organization may evolve as the architecture develops.

## Project Scope

KieselIDE is an independent implementation of a development environment for the Quartz language. It does not claim authorship of Quartz, the AIFS format, or Averest.

Averest currently supplies the Quartz-to-AIFS compilation stage. Kiesel's own simulator handles AIFS execution, and KieselCompiler is being developed as an independent compiler infrastructure.

## License

License information will be added when the project's distribution and licensing model is finalized.

---

**KieselIDE — A native development environment for Quartz, built as part of the Kiesel ecosystem.**
