# Durendal

[![pipeline status](https://gitlab.com/assets/images/status-badges/pipeline-status.svg)](#)
[![latest release](https://gitlab.com/assets/images/status-badges/release.svg)](#)
[![license](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Durendal is an emulator engine for the Qualcomm BREW (Binary Runtime Environment for Wireless) mobile platform, enabling classic mobile games and applications (such as JAMDAT Bowling) to run locally on modern macOS machines. It emulates the ARM CPU utilizing the Unicorn engine and bridges BREW system calls via a High-Level Emulation (HLE) layer.

---

## Features

- **ARM Emulation**: CPU execution environment powered by the Unicorn engine.
- **BREW HLE Bridge**: High-level implementation of BREW APIs, dynamic loader structures, and applet lifecycle management.
- **Asset Parsing**: Custom parsers for mobile files like `.mod` (executables), `.mif` (app info metadata), and `.bar` (resource archives).
- **CMake Build Pipeline**: Easily compiled with standard makefiles and modern C++ compilers.

---

## Building

Requires standard development packages (like `cmake` and dependency libraries).

```bash
mkdir build && cd build
cmake ..
make
```
