<div align="center">

<img src="https://capsule-render.vercel.app/api?type=waving&height=215&color=0:0B0F17,55:131A2A,100:241B3D&fontColor=F3F6FF&fontAlignY=35&text=Kiesel%20IDE&fontSize=56&desc=Quartz%20Editor%20%C2%B7%20Native%20AIFS%20Engine%20%C2%B7%20Time-Travel%20Debugger&descSize=16&descAlignY=61&stroke=7CC4FA&strokeWidth=1.5&animation=twinkling" alt="Kiesel IDE" width="100%"/>

<a href="https://github.com/samien204811/Kiesel-IDE/releases/tag/v0.1.0-preview">
  <img src="https://readme-typing-svg.demolab.com?font=JetBrains+Mono&weight=500&size=17&duration=2600&pause=950&color=7CC4FA&center=true&vCenter=true&width=720&lines=Native+C%2B%2B+IDE+for+Quartz+programs;Docking+Dear+ImGui+workspace+%2B+OpenGL+3.2;Native+AIFS+execution+%26+trace+history;Deterministic+time-travel+debugging+in+progress" alt="Kiesel IDE capabilities"/>
</a>

[![Download macOS ARM64](https://img.shields.io/badge/Download-macOS%20ARM64-2ea043?style=for-the-badge&logo=apple&logoColor=white)](https://github.com/samien204811/Kiesel-IDE/releases/tag/v0.1.0-preview)
[![Website](https://img.shields.io/badge/Website-Visit-58a6ff?style=for-the-badge&logo=githubpages&logoColor=white)](https://samien204811.github.io/Kiesel-IDE/)
![C++](https://img.shields.io/badge/C%2B%2B-Native-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![CMake](https://img.shields.io/badge/Build-CMake-064F8C?style=for-the-badge&logo=cmake&logoColor=white)
![OpenGL](https://img.shields.io/badge/OpenGL-3.2-5586A4?style=for-the-badge&logo=opengl&logoColor=white)
![Dear ImGui](https://img.shields.io/badge/UI-Dear%20ImGui-bc8cff?style=for-the-badge)
![Status](https://img.shields.io/badge/Status-Preview%20v0.1.0-f0883e?style=for-the-badge)

[Overview](#-overview) · [Quick Install](#-quick-install) · [Features](#-features) · [Architecture](#-architecture) · [Status](#-development-status) · [Roadmap](#-roadmap) · [Ecosystem](#-kiesel-ecosystem)

</div>

---

## Overview

**Kiesel IDE** is a C++ desktop IDE that brings Quartz development, compilation, AIFS simulation, and debugging into one integrated environment.

Built with **Dear ImGui, GLFW, and OpenGL**, it combines a dedicated Quartz source editor, workspace management, compiler integration, and a native AIFS simulation engine. It is part of the broader **Kiesel ecosystem**, alongside **KieselCompiler**, an independent compiler infrastructure being developed to progressively replace external language-processing dependencies.

```mermaid
flowchart LR
    Q[Quartz Source] --> C[Averest Compiler]
    C --> A[AIFS Model]
    A --> S[Native Simulator]
    S --> D[History & Debugger]
```

> [!NOTE]
> Averest currently handles Quartz-to-AIFS compilation, while Kiese lIDE uses its **own native simulator** to execute the generated AIFS representation. The long-term goal is a workflow that is entirely maintainable within the Kiesel ecosystem.

---

## Quick Install

Download the self-contained archive from [GitHub Releases](https://github.com/samien204811/Kiesel-IDE/releases/latest) and grab **`Kiesel-IDE-v0.1.0-preview-macos-arm64.zip`** plus **`SHA256SUMS.txt`**.

1. Verify the checksum:
   ```bash
   shasum -a 256 -c SHA256SUMS.txt
   ```
2. Extract the archive and clear macOS quarantine if Gatekeeper blocks first launch:
   ```bash
   unzip Kiesel-IDE-v0.1.0-preview-macos-arm64.zip
   xattr -dr com.apple.quarantine Kiesel-IDE-v0.1.0-preview
   ```
3. Run the IDE:
   ```bash
   ./Kiesel-IDE-v0.1.0-preview/KieselIDE
   ```

---

## Features

| Area                         | Capabilities                                                                                  |
| :--------------------------- | :-------------------------------------------------------------------------------------------- |
| **Desktop Environment**      | Native C++ desktop app, GLFW/OpenGL rendering, Dear ImGui docking, modular architecture       |
| **Quartz Editor**            | Integrated source editor, Quartz syntax highlighting, file load/save, dark theme              |
| **Workspace Management**     | Working-directory selection, file tree browsing, load/save/refresh operations                 |
| **Compiler Integration**     | Averest discovery, Quartz-to-AIFS compilation, diagnostic capture, compile-and-simulate flow  |
| **Native AIFS Simulation**   | Native AIFS loading, execution, state-transition tracking, traces, and logs                   |
| **Debugging Infrastructure** | Recorded simulation history; _planned:_ variable inspection, state diffs, timeline navigation |

---

## Architecture

Kiesel IDE separates the graphical interface from compilation and simulation logic so each subsystem can evolve independently.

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
    classDef ui fill:#1f6feb22,stroke:#58a6ff,color:#c9d1d9
    classDef core fill:#8957e522,stroke:#bc8cff,color:#c9d1d9
    class APP,STATE,ED,WS,CON ui
    class TC,SIM,DBG core
```

| Component                 | Responsibility                                  |
| :------------------------ | :---------------------------------------------- |
| **Application**           | Window lifecycle, rendering, and initialization |
| **Application State**     | Shared application and workflow state           |
| **Workspace**             | Project files and filesystem operations         |
| **Editor**                | Quartz source editing                           |
| **Toolchain Integration** | External compiler invocation                    |
| **AIFS Simulator**        | Native model execution                          |
| **Console**               | Diagnostics, logs, and execution output         |
| **Debugger**              | Simulation history and state inspection         |

### Technology Stack

| Technology           | Purpose                         |
| :------------------- | :------------------------------ |
| **C++**              | Core application                |
| **CMake**            | Build system                    |
| **GLFW**             | Window and input management     |
| **OpenGL 3.2**       | Rendering                       |
| **Dear ImGui**       | Graphical interface             |
| **ImGui TextEditor** | Source editing                  |
| **Averest**          | Current Quartz-to-AIFS compiler |

---

## Development Status

| Subsystem                                 | Status                                        |
| :---------------------------------------- | :-------------------------------------------- |
| Desktop application and docking interface | Implemented                                   |
| Quartz editor                             | Foundation implemented                        |
| Workspace and file management             | Foundation implemented                        |
| Averest integration                       | Working compilation workflow                  |
| Native AIFS simulator                     | Foundation implemented; compatibility ongoing |
| Simulation traces and logging             | Foundation implemented                        |
| Time-travel debugger                      | In development                                |
| Variable inspector                        | Planned                                       |
| AIFS explorer                             | Planned                                       |
| KieselCompiler integration                | Planned                                       |
| Advanced simulation visualization         | Planned                                       |

---

## Roadmap

```mermaid
timeline
    title Kiesel IDE Roadmap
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

## Kiesel Ecosystem

```mermaid
flowchart LR
    IDE["Kiesel IDE<br/>Editor · Workspace · Simulation · Debugger"]
    KC["KieselCompiler<br/>Quartz/AIFS Frontends · Semantic Analysis · IRs"]
    AV["Averest<br/>Current Compiler"]
    IDE -. today .-> AV
    IDE == planned ==> KC
    style IDE fill:#1f6feb22,stroke:#58a6ff,color:#c9d1d9
    style KC fill:#8957e522,stroke:#bc8cff,color:#c9d1d9
    style AV fill:#f0883e22,stroke:#f0883e,color:#c9d1d9
```

| Project            | Responsibility                                                                                                              |
| :----------------- | :-------------------------------------------------------------------------------------------------------------------------- |
| **Kiesel IDE**      | Graphical development environment, workspace, simulation interface, and debugging                                           |
| **KieselCompiler** | Independent Quartz frontend, AIFS frontend, semantic analysis, intermediate representations, and compilation infrastructure |

---

## Design Principles

| Principle            | Meaning                                                                                  |
| :------------------- | :--------------------------------------------------------------------------------------- |
| **Modularity**       | Keep application, editor, compiler, simulator, and debugger responsibilities separate    |
| **Independence**     | Progressively reduce reliance on external toolchain components                           |
| **Correctness**      | Validate language and AIFS semantics against real programs and generated representations |
| **Extensibility**    | Support additional analysis, debugging, and compilation capabilities                     |
| **Native execution** | Make the Kiesel simulator responsible for AIFS execution                                 |

<details>
<summary><b>Project Structure</b></summary>

The project is organized into application, editor, workspace, toolchain, and simulation subsystems. Exact directory organization may evolve as the architecture develops.

</details>

<details>
<summary><b>Project Scope</b></summary>

Kiesel IDE is an independent implementation of a development environment for the Quartz language. It does not claim authorship of Quartz, the AIFS format, or Averest.

Averest currently supplies the Quartz-to-AIFS compilation stage. Kiesel's own simulator handles AIFS execution, and KieselCompiler is being developed as an independent compiler infrastructure.

</details>

---

## License

Licensed under the Apache License, Version 2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE) for details.

<div align="center">

<img src="https://capsule-render.vercel.app/api?type=waving&height=120&section=footer&color=0:241B3D,50:131A2A,100:0B0F17&stroke=C4A7FF&strokeWidth=1.5&animation=fadeIn" alt="Kiesel IDE footer" width="100%"/>

</div>
