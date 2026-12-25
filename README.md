<div align="center">

<img src="assets/banner.svg" alt="KieselIDE banner" width="100%"/>

<br/>

[![Website](https://img.shields.io/badge/Website-Visit-58a6ff?style=for-the-badge&logo=githubpages&logoColor=white)](https://samien204811.github.io/Kiesel-IDE/)
![C++](https://img.shields.io/badge/C%2B%2B-Native-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![CMake](https://img.shields.io/badge/Build-CMake-064F8C?style=for-the-badge&logo=cmake&logoColor=white)
![OpenGL](https://img.shields.io/badge/OpenGL-3.2-5586A4?style=for-the-badge&logo=opengl&logoColor=white)
![Dear ImGui](https://img.shields.io/badge/UI-Dear%20ImGui-bc8cff?style=for-the-badge)
![Status](https://img.shields.io/badge/Status-In%20Development-f0883e?style=for-the-badge)

**An independent desktop development environment for the Quartz programming language.**

[Overview](#-overview) · [Features](#-features) · [Architecture](#-architecture) · [Status](#-development-status) · [Roadmap](#-roadmap) · [Ecosystem](#-kiesel-ecosystem)

</div>

---

## ✨ Overview

**KieselIDE** is a C++ desktop IDE that brings Quartz development, compilation, AIFS simulation, and debugging into one
integrated environment.

Built with **Dear ImGui, GLFW, and OpenGL**, it combines a dedicated Quartz source editor, workspace management,
compiler integration, and a native AIFS simulation engine.

It is part of the broader **Kiesel ecosystem**, alongside **KieselCompiler**, an independent compiler infrastructure
being developed to progressively replace external language-processing dependencies.

> **Download (macOS ARM64):** Get the self-contained archive from [GitHub Releases](https://github.com/samien204811/Kiesel-IDE/releases/latest) — look for **`Kiesel-IDE-v0.1.0-preview-macos-arm64.zip`** and **`SHA256SUMS.txt`**.

[![Download macOS ARM64](https://img.shields.io/badge/download-macOS%20ARM64-blue)](https://github.com/samien204811/Kiesel-IDE/releases/tag/v0.1.0-preview)

<div align="center">
<img src="assets/pipeline.svg" alt="Workflow: Quartz source, compilation, AIFS, native simulator, debugging" width="100%"/>
</div>

> [!NOTE]
> Averest currently handles Quartz-to-AIFS compilation, while KieselIDE uses its **own native simulator** to execute the
generated AIFS representation. The long-term goal is a workflow that is entirely maintainable within the Kiesel
ecosystem.

---

## 🚀 Features

<table>
<tr>
<td width="50%" valign="top">

### 🖥️ Desktop Environment

- Native C++ desktop application
- GLFW and OpenGL rendering
- Dear ImGui interface with **docking** support
- Modular application architecture

### ✍️ Quartz Editor

- Integrated source-code editor
- Quartz language configuration and **syntax highlighting**
- Source-file loading and saving
- Dark editor theme

### 📁 Workspace Management

- Working-directory management
- Workspace file browsing
- Source-file selection
- File loading, saving, and refreshing

</td>
<td width="50%" valign="top">

### 🔧 Compiler Integration

- Averest executable discovery
- Quartz-to-AIFS compilation
- External process integration
- Compilation output and diagnostic capture
- Integrated **compile-and-simulate** workflow

### ⚙️ Native AIFS Simulation

- Native AIFS document processing
- Simulation execution
- State-transition tracking
- Execution traces and simulation results
- Simulation logging

### 🐞 Debugging Infrastructure

- Recorded simulation history
- Foundation for **time-travel debugging**
- *Planned:* variable inspection and state-change visualization
- *Planned:* timeline-based execution navigation

</td>
</tr>
</table>

---

## 🏗️ Architecture

KieselIDE is organized around independent subsystems. The graphical interface is kept separate from compilation and
simulation logic, so each component can evolve on its own.

```mermaid
flowchart LR
    subgraph UI["Interface"]
        APP[Application] --- STATE[Application State]
        ED[Editor]
        WS[Workspace]
        CON[Console]
    end
    subgraph CORE["Core"]
        TC[Toolchain Integration]
        SIM[AIFS Simulator]
        DBG[Debugger]
    end
    ED --> WS
    APP --> TC
    TC -->|AIFS| SIM
    SIM -->|history| DBG
    TC -.->|diagnostics| CON
    SIM -.->|logs| CON
    DBG -.->|inspection| CON
    classDef ui fill: #1f6feb22, stroke: #58a6ff, color: #c9d1d9;
    classDef core fill: #8957e522, stroke: #bc8cff, color: #c9d1d9;
    class APP, STATE, ED, WS, CON ui;
    class TC, SIM, DBG core;
```

| Component                    | Responsibility                                  |
|------------------------------|-------------------------------------------------|
| 🪟 **Application**           | Window lifecycle, rendering, and initialization |
| 🧠 **Application State**     | Shared application and workflow state           |
| 📂 **Workspace**             | Project files and filesystem operations         |
| ✏️ **Editor**                | Quartz source editing                           |
| 🔌 **Toolchain Integration** | External compiler invocation                    |
| ⚡ **AIFS Simulator**        | Native model execution                          |
| 📜 **Console**               | Diagnostics, logs, and execution output         |
| 🕰️ **Debugger**              | Simulation history and state inspection         |

### 🧰 Technology Stack

| Technology                                                                               | Purpose                         |
|------------------------------------------------------------------------------------------|---------------------------------|
| ![C++](https://img.shields.io/badge/-C%2B%2B-00599C?logo=cplusplus&logoColor=white)      | Core application                |
| ![CMake](https://img.shields.io/badge/-CMake-064F8C?logo=cmake&logoColor=white)          | Build system                    |
| ![GLFW](https://img.shields.io/badge/-GLFW-444?logo=glfw&logoColor=white)                | Window and input management     |
| ![OpenGL](https://img.shields.io/badge/-OpenGL%203.2-5586A4?logo=opengl&logoColor=white) | Rendering                       |
| ![ImGui](https://img.shields.io/badge/-Dear%20ImGui-bc8cff)                              | Graphical interface             |
| ![TextEditor](https://img.shields.io/badge/-ImGui%20TextEditor-58a6ff)                   | Source editing                  |
| ![Averest](https://img.shields.io/badge/-Averest-f0883e)                                 | Current Quartz-to-AIFS compiler |

---

## 📊 Development Status

| Subsystem                                 | Status                                           |
|-------------------------------------------|--------------------------------------------------|
| Desktop application and docking interface | ✅ Implemented                                   |
| Quartz editor                             | 🟢 Implemented foundation                        |
| Workspace and file management             | 🟢 Implemented foundation                        |
| Averest integration                       | ✅ Working compilation workflow                  |
| Native AIFS simulator                     | 🟡 Implemented foundation; compatibility ongoing |
| Simulation traces and logging             | 🟢 Implemented foundation                        |
| Time-travel debugger                      | 🛠️ In development                                |
| Variable inspector                        | 🗓️ Planned                                       |
| AIFS explorer                             | 🗓️ Planned                                       |
| KieselCompiler integration                | 🗓️ Planned                                       |
| Advanced simulation visualization         | 🗓️ Planned                                       |

---

## 🗺️ Roadmap

```mermaid
timeline
    title KieselIDE Roadmap
    Done: Desktop architecture: ImGui docking: Quartz editor: Workspace and files: Averest workflow: Native AIFS simulator
    Next: AIFS compatibility and semantic correctness: Timeline-based debugging
    Later: Variable inspection and state-change visualization: Structured AIFS explorer
    Future: KieselCompiler integration: Cross-platform support
```

- [x] Establish the desktop application architecture
- [x] Integrate Dear ImGui docking
- [x] Implement the Quartz editor
- [x] Establish workspace and file management
- [x] Integrate the Averest compilation workflow
- [x] Establish a native AIFS simulator
- [ ] Expand AIFS compatibility and semantic correctness
- [ ] Develop timeline-based simulation debugging
- [ ] Implement variable inspection and state-change visualization
- [ ] Build a structured AIFS explorer
- [ ] Integrate KieselCompiler
- [ ] Expand cross-platform support

---

## 🌐 Kiesel Ecosystem

```mermaid
flowchart LR
    IDE["🖥️ <b>KieselIDE</b><br/>Editor · Workspace<br/>Simulation · Debugging"]
    KC["⚙️ <b>KieselCompiler</b><br/>Quartz and AIFS frontends<br/>Semantic analysis · IRs"]
    AV["Averest<br/>(current compiler)"]
    IDE -. today .-> AV
    IDE == planned ==> KC
    style IDE fill: #1f6feb22, stroke: #58a6ff, color: #c9d1d9
    style KC fill: #8957e522, stroke: #bc8cff, color: #c9d1d9
    style AV fill: #f0883e22, stroke: #f0883e, color: #c9d1d9
```

| Project            | Responsibility                                                                                                              |
|--------------------|-----------------------------------------------------------------------------------------------------------------------------|
| **KieselIDE**      | Graphical development environment, workspace, simulation interface, and debugging                                           |
| **KieselCompiler** | Independent Quartz frontend, AIFS frontend, semantic analysis, intermediate representations, and compilation infrastructure |

The intended architecture keeps the IDE independent of the compiler implementation. KieselCompiler will progressively
provide native language-processing functionality to KieselIDE as compatibility is established.

---

## 🎯 Design Principles

|    | Principle            | Meaning                                                                                  |
|----|----------------------|------------------------------------------------------------------------------------------|
| 🧩 | **Modularity**       | Keep application, editor, compiler, simulator, and debugger responsibilities separate    |
| 🕊️ | **Independence**     | Progressively reduce reliance on external toolchain components                           |
| ✅ | **Correctness**      | Validate language and AIFS semantics against real programs and generated representations |
| 🔭 | **Extensibility**    | Support additional analysis, debugging, and compilation capabilities                     |
| ⚡ | **Native execution** | Make the Kiesel simulator responsible for AIFS execution                                 |

---

<details>
<summary><b>📦 Project Structure</b></summary>
<br/>

The project is organized into application, editor, workspace, toolchain, and simulation subsystems. Exact directory
organization may evolve as the architecture develops.

</details>

<details>
<summary><b>⚖️ Project Scope</b></summary>
<br/>

KieselIDE is an independent implementation of a development environment for the Quartz language. It does not claim
authorship of Quartz, the AIFS format, or Averest.

Averest currently supplies the Quartz-to-AIFS compilation stage. Kiesel's own simulator handles AIFS execution, and
KieselCompiler is being developed as an independent compiler infrastructure.

</details>

<details>
<summary><b>📄 License</b></summary>
<br/>

License information will be added when the project's distribution and licensing model is finalized.

</details>

---

<div align="center">

**KieselIDE — A native development environment for Quartz, built as part of the Kiesel ecosystem.**

<sub>Edit › Compile › Simulate › Debug</sub>

</div>

## License

Licensed under the Apache License, Version 2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE) for details.
