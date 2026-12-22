# KieselIDE — Project Overview and Development Roadmap

## 1. Project Overview

**KieselIDE** is an independent desktop Integrated Development Environment (IDE) designed for developing, compiling,
inspecting, and simulating programs written in the Quartz language.

The project aims to provide a modern, self-contained development environment for Quartz, with a graphical editor,
workspace management, integrated compilation, native AIFS execution, and debugging facilities.

Rather than relying on the original Averest toolchain for every stage of development and execution, KieselIDE is
designed around a progressively independent architecture. Averest currently provides the Quartz-to-AIFS compilation
step, while Kiesel's own native simulator is responsible for executing the resulting AIFS representation.

KieselIDE is also intended to become the graphical development environment for the independent **KieselCompiler**
project. The two projects have separate responsibilities:

- **KieselIDE:** The graphical development environment and user-facing development workflow.
- **KieselCompiler:** The independent compiler infrastructure, Quartz frontend, AIFS frontend, semantic analysis,
  intermediate representations, and future compilation backends.

The long-term objective is to create an integrated Quartz development ecosystem without making the IDE dependent on the
original toolchain for its core functionality.

---

## 2. Motivation

The project was initiated to explore a more modern and extensible development environment for Quartz.

The existing development workflow relies on external command-line tools for compilation, AIFS processing, simulation,
and other operations. Although these tools provide established functionality, integrating them into a convenient
graphical workflow requires additional infrastructure.

KieselIDE addresses this by bringing development activities into one environment:

- Editing Quartz source files.
- Managing project workspaces and source files.
- Compiling Quartz programs.
- Inspecting generated AIFS representations.
- Executing simulations.
- Reviewing execution logs and state transitions.
- Navigating simulation results through debugging tools.

The project also provides an opportunity to develop a deeper understanding of compiler integration, programming-language
tooling, simulation engines, and desktop application architecture.

---

## 3. Technology Stack

| Component                   | Technology                                              |
|-----------------------------|---------------------------------------------------------|
| Programming language        | C++                                                     |
| Graphics API                | OpenGL 3.2                                              |
| Window and input management | GLFW                                                    |
| GUI framework               | Dear ImGui                                              |
| Text editor                 | ImGui-based TextEditor                                  |
| Build system                | CMake                                                   |
| Original Quartz compiler    | Averest                                                 |
| Native simulation engine    | Kiesel AIFS Simulator                                   |
| Target operating system     | macOS initially, with portability as a design objective |

The application uses GLFW and OpenGL to create the desktop window and render the interface. Dear ImGui provides the
docking interface and application panels.

A dedicated Quartz language definition and dark editor palette are used to provide a more suitable source-editing
experience.

---

## 4. Application Architecture

KieselIDE follows a modular desktop-application architecture.

Its major components include:

1. **Application Layer**
    - Initializes the application.
    - Creates and manages the main window.
    - Initializes ImGui and docking.
    - Controls the application rendering loop.

2. **Application State**
    - Maintains the current working directory.
    - Tracks the currently selected source file.
    - Stores workspace file information.
    - Maintains console output and simulation state.
    - Tracks toolchain configuration.

3. **Workspace and File Management**
    - Opens and reads source files.
    - Saves modifications.
    - Refreshes workspace contents.
    - Maintains the relationship between the current editor document and its filesystem location.

4. **Editor**
    - Provides Quartz source editing.
    - Uses syntax highlighting.
    - Supports the application's dark visual theme.
    - Integrates with compilation and simulation workflows.

5. **Toolchain Integration**
    - Discovers the Averest executable.
    - Invokes the Quartz-to-AIFS compilation process.
    - Captures external process output and diagnostics.
    - Makes generated intermediate files available to subsequent stages.

6. **Native Simulation Engine**
    - Loads AIFS documents.
    - Executes the represented system.
    - Maintains simulation state.
    - Records state transitions and execution traces.
    - Produces simulation results and logs.

7. **Console and Debugging Interface**
    - Presents application and toolchain output.
    - Displays simulation information.
    - Provides a foundation for inspecting execution history and variable states.

### High-level architecture

```text
                    KIESEL IDE
                        |
        +---------------+---------------+
        |               |               |
   Application      Workspace        User Interface
      State         / File System         |
        |               |          +-----+------+
        |               |          |     |      |
        |               |        Editor Toolbar Console
        |               |          |
        +---------------+----------+
                        |
                 Development Flow
                        |
                 Quartz Source (.qrz)
                        |
                 Averest Compiler
                  -qrz2aifs
                        |
                 AIFS Representation
                     (.aifs)
                        |
              Kiesel Native Simulator
                        |
                 Simulation Results
                        |
              Trace / State Inspection
                        |
                 Debugging Interface
```

The architecture deliberately separates compilation from simulation. Averest currently translates Quartz source into
AIFS; it is not the simulator used by KieselIDE.

---

## 5. Implemented Functionality

### 5.1 Desktop Application

The application has a functioning GLFW/OpenGL desktop interface using Dear ImGui.

The main application initializes the docking interface and manages the following primary panels:

- Toolbar
- Workspace sidebar
- Quartz source editor
- Console and debugging area

The interface is structured to support future panels without coupling all functionality to the main rendering loop.

### 5.2 Quartz Source Editor

The IDE integrates an ImGui-based TextEditor component configured for Quartz.

Implemented editor functionality includes:

- Source-file loading.
- Text editing.
- Saving files.
- Quartz language configuration.
- Syntax highlighting.
- Dark editor styling.

The editor is integrated with the workspace and application state.

### 5.3 Workspace and File Management

The workspace subsystem provides basic project and file management.

The application maintains:

- Working directory.
- Current source file.
- Workspace file collection.
- File-loading and saving operations.
- Workspace refresh functionality.

This provides the foundation for a more complete project-oriented development experience.

### 5.4 Averest Integration

KieselIDE currently uses Averest as the Quartz-to-AIFS compiler.

The established compilation workflow is:

1. Save the current Quartz source file.
2. Locate the Averest executable.
3. Invoke the Quartz-to-AIFS compilation operation.
4. Generate the corresponding AIFS file.
5. Make the generated representation available to the native simulator.

The executable-discovery mechanism is designed to support configuration through `AVEREST_PATH`, common installation
locations, and the system `PATH`, rather than depending exclusively on a hardcoded executable location.

Averest's role is deliberately limited in the intended architecture: it supplies the compilation stage while Kiesel
develops its own AIFS execution infrastructure.

### 5.5 Native AIFS Simulation

KieselIDE includes a native AIFS simulator under the Kiesel codebase.

The simulator is intended to own:

- AIFS loading and interpretation.
- Execution of the represented system.
- State transitions.
- Simulation traces.
- Simulation results.
- Log generation.

This is an important architectural distinction: the generated `.aifs` file is an intermediate representation, not an
executable program. Kiesel's simulator interprets that representation.

The simulator has already been exercised against Averest-generated AIFS files. Compatibility work remains necessary,
including support for constructs such as `<abbrev>` declarations and the correct evaluation of ordered abbreviations and
binary AIFS constants.

### 5.6 Compilation and Simulation Workflow

The F5 shortcut is associated with the integrated compile-and-simulate workflow.

The intended sequence is:

```text
Save Source
    |
    v
Compile Quartz
    |
    v
Generate AIFS
    |
    v
Load AIFS
    |
    v
Run Native Simulation
    |
    v
Record Execution Trace
    |
    v
Display Results and Logs
```

Compilation must use the current saved source, and simulation must consume the freshly generated AIFS representation
rather than an outdated intermediate file.

---

## 6. Simulation and Debugging Design

Simulation is one of the central features of KieselIDE.

The long-term goal is not merely to execute an AIFS model, but to make its execution understandable and inspectable
through a graphical interface.

### 6.1 Execution Trace

The native simulator records execution results as a sequence of simulation states.

Each recorded frame can be used to inspect the system at a particular point in its execution.

This recorded history provides the foundation for debugging and replay.

### 6.2 Time-Travel Debugging

The planned debugger uses recorded simulation results rather than requiring the simulator to execute incrementally every
time the user navigates through history.

The proposed navigation controls include:

- First frame.
- Previous frame.
- Next frame.
- Last frame.
- Timeline slider.

This allows users to move through a completed simulation and examine its recorded states.

### 6.3 Variable Inspector

The planned variable inspector will display the values of variables in the selected simulation frame.

Additional functionality includes:

- Variable-state inspection.
- Detection of values changed between consecutive frames.
- Highlighting state changes.
- Reviewing the evolution of variables throughout execution.

### 6.4 Console and Logs

The console provides a unified location for application output, compilation diagnostics, and simulation information.

Planned usability improvements include:

- Clearing console output.
- Copying console contents.
- Separating compiler diagnostics from simulator output.
- Displaying execution errors in a readable format.

### 6.5 Future Debugging Capabilities

The architecture can later be extended with:

- Breakpoints.
- Play and pause controls.
- Execution-speed controls.
- Conditional inspection.
- Event-state visualization.
- Macrostep-level execution inspection.

These are future capabilities, not claims about the current implementation.

---

## 7. Relationship with KieselCompiler

KieselIDE and KieselCompiler are separate projects with complementary responsibilities.

| Aspect                      | KieselIDE                                                  | KieselCompiler                                          |
|-----------------------------|------------------------------------------------------------|---------------------------------------------------------|
| Primary purpose             | Graphical development environment                          | Independent compiler infrastructure                     |
| Main responsibility         | Editing, project management, execution workflow, debugging | Parsing, semantic analysis, IR, compilation             |
| User interface              | Dear ImGui desktop application                             | Command-line interface initially                        |
| Quartz frontend             | Currently relies on Averest for compilation                | Independent Quartz lexer, parser, AST, and analysis     |
| AIFS processing             | Native simulation and inspection workflow                  | Independent AIFS frontend and analysis                  |
| Intermediate representation | Consumes AIFS for simulation                               | Develops compiler-oriented intermediate representations |
| Execution                   | Native AIFS simulator                                      | Future runtime/backend integration                      |
| Integration                 | Provides the graphical interface                           | Provides independent language-processing services       |

The intended future integration is:

```text
                 KIESEL ECOSYSTEM
                        |
              +---------+---------+
              |                   |
           KieselIDE         KieselCompiler
              |                   |
        Graphical UI         Compiler Core
              |                   |
        Editor / Files       Quartz Frontend
              |                   |
        Build Workflow       AIFS Frontend
              |                   |
        Simulation UI        Semantic Analysis
              |                   |
        Native Simulator     Intermediate IR
              |                   |
              +---------+---------+
                        |
                Shared Language Tools
```

The separation ensures that the compiler does not depend on the GUI and that the IDE can evolve independently of the
compiler implementation.

---

## 8. Design Principles

The project follows several architectural principles.

**1. Separation of concerns**

The editor, workspace, compiler integration, simulator, and debugger should remain independently maintainable.

**2. Native execution**

The native AIFS simulator should own simulation execution rather than delegating it to Averest.

**3. Independent compiler development**

KieselCompiler should progressively replace the external compiler dependency without requiring a redesign of the IDE.

**4. Extensibility**

New panels, compiler backends, analysis tools, and debugging facilities should be possible without restructuring the
entire application.

**5. Correctness over superficial compatibility**

AIFS support should be based on actual format semantics and validated against real generated files, not merely on
accepting XML elements.

**6. Clear component ownership**

The IDE owns the graphical development workflow; the compiler owns language processing; the simulator owns execution
semantics.

---

## 9. Development Roadmap

### Phase 1 — Core Desktop IDE

**Status: Implemented foundation**

- GLFW/OpenGL application.
- Dear ImGui interface.
- Docking support.
- Application state.
- Workspace sidebar.
- Quartz editor.
- Console panel.
- Basic file loading and saving.

### Phase 2 — Toolchain Integration

**Status: Core workflow established**

- Averest executable discovery.
- Quartz-to-AIFS compilation.
- External process integration.
- Compilation output capture.
- Generated AIFS handling.
- F5 compile-and-simulate workflow.

### Phase 3 — Native AIFS Simulator

**Status: Implemented foundation; compatibility work ongoing**

- Native AIFS loading.
- XML document processing.
- Simulation execution.
- State transitions.
- Execution traces.
- Simulation results.
- Log generation.
- Ordered abbreviation evaluation.
- Binary constant compatibility.
- Broader compatibility testing against real Averest-generated AIFS files.

### Phase 4 — Integrated Debugger

**Status: Design and integration work**

- Persistent simulation results.
- Frame navigation.
- Timeline control.
- Variable inspector.
- State-change highlighting.
- Console improvements.
- Execution history visualization.

### Phase 5 — AIFS Explorer

**Status: Planned**

- Hierarchical AIFS document inspection.
- Module and component navigation.
- Data-flow inspection.
- Control-flow inspection.
- Variable and event metadata.
- Abbreviation inspection.
- Structured representation visualization.

### Phase 6 — KieselCompiler Integration

**Status: Planned**

- Integrate the independent Quartz frontend.
- Replace external compilation where compatibility is established.
- Integrate compiler diagnostics into the IDE.
- Consume compiler-generated intermediate representations.
- Share source-management and diagnostic infrastructure where appropriate.
- Maintain a clean boundary between GUI and compiler libraries.

### Phase 7 — Advanced Development Tools

**Status: Future development**

- Breakpoint support.
- Play/pause simulation controls.
- Macrostep visualization.
- Event-state inspection.
- Dependency visualization.
- Compiler intermediate-representation viewer.
- More advanced project and workspace management.

### Phase 8 — Platform and Ecosystem Expansion

**Status: Long-term objective**

- Improve cross-platform portability.
- Expand build and toolchain configuration.
- Support additional compiler backends.
- Improve project packaging and distribution.
- Establish a cohesive Kiesel development ecosystem.

---

## 10. Current Technical Challenges

The most important challenges are architectural and semantic rather than purely visual.

### AIFS Compatibility

The native simulator must support the actual structures produced by Averest, including abbreviation declarations, binary
constants, and their evaluation order.

### Simulation Correctness

The simulator must reproduce the intended semantics of AIFS models, including control flow, data flow, state
transitions, and event behavior.

### Debugger Integration

The recorded execution trace must be represented in a way that supports efficient navigation and accurate variable
inspection.

### Compiler Independence

KieselCompiler must eventually provide a reliable alternative to the external Quartz compilation stage. This requires
compatibility testing against real Quartz programs and generated AIFS representations.

### Component Boundaries

The IDE, compiler, and simulator must remain independently testable and reusable. The GUI should not become responsible
for language semantics or execution logic.

---

## 11. Long-Term Vision

KieselIDE is intended to become more than a graphical text editor for Quartz.

The long-term vision is a complete development environment that integrates:

- A native Quartz development workflow.
- An independent compiler.
- A structured AIFS processing system.
- A native simulation engine.
- An interactive execution debugger.
- Compiler and dependency visualization.
- Extensible analysis and code-generation tools.

The broader objective is to establish a modular, independently maintainable ecosystem in which each component has a
clearly defined responsibility.

KieselIDE provides the interface through which developers interact with this ecosystem, while KieselCompiler provides
the language-processing infrastructure behind it.

---

## 12. Academic and Originality Statement

KieselIDE is an independent software-development project created to explore and implement a modern development
environment for the Quartz language and its associated AIFS representation.

The application architecture, graphical interface, workspace management, compiler integration, native simulation
infrastructure, and debugging facilities are developed as part of the Kiesel project.

The project uses Averest as an existing Quartz-to-AIFS compilation tool during its current development stage. It does
not claim authorship of the Quartz language, AIFS format, or original Averest implementation.

The objective is to develop an independently maintainable development environment and progressively replace external
dependencies where technically and semantically feasible.

The project is intended as an engineering and educational undertaking involving desktop application development,
compiler integration, programming-language infrastructure, simulation systems, and software architecture.

---

**Project:** KieselIDE  
**Language:** C++  
**Interface:** GLFW, OpenGL 3.2, Dear ImGui  
**Primary language:** Quartz  
**Intermediate representation:** AIFS  
**Current compiler integration:** Averest  
**Simulation engine:** Native Kiesel AIFS Simulator  
**Related project:** KieselCompiler  
**Development objective:** An independent and extensible Quartz development environment.