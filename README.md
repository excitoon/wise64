# wise64

Standalone installer and uninstaller for legacy 16-bit Wise Installation System packages on Windows x64, ARM64, and ARM32, with built-in `ntvdmux` provider support.

## Features

* **Standalone binaries:** Built with Win32 APIs and `/NODEFAULTLIB`.
* **Architecture-specific packages:** Each x64, ARM64, or ARM32 package includes `wise64.exe` and a matching `wise64.dll`. The x64 build uses subsystem version 5.02 for the intended Windows XP x64 baseline.
* **Standalone CLI & `ntvdmux` provider:** Wise64 can run from the command line. The MSI writes the NTVDMUX provider registration.

---

## Command-Line Usage

`wise64.exe` can be invoked directly on a legacy Wise installer executable, a 16-bit Wise uninstaller stub, or a Wise installation log:

```bat
:: Unpack / install a 16-bit Wise installer package
wise64.exe SETUP.EXE [/D <destination_dir>] [/S]

:: Extract embedded Wise overlay streams without prompts
wise64.exe --extract SETUP.EXE <output_dir>

:: Uninstall an application from its Wise installation log (or adjacent uninstaller stub)
wise64.exe <uninstaller.exe | INSTALL.LOG> [/S]

:: Probe a target file and return a 0..100 confidence exit code
wise64.exe --probe <target.exe>
```

### Flags

* `/D <dir>` or `--dir <dir>` — Target output directory for extraction/installation.
* `/S` or `/A` — Silent / automatic mode (suppresses confirmation dialogs).
* `--extract` — Extracts raw DEFLATE streams from the Wise overlay.
* `--probe <file>` — Returns a confidence score (`0` = no match, `90..98` = Wise package/uninstaller) via process exit code.

---

## `ntvdmux` Provider Integration

NTVDMUX loads `wise64.dll` and calls `NtvdmuxProbe` to identify a package. When Wise64 wins, NTVDMUX calls `NtvdmuxRun` in the same loaded DLL. Use the same architecture for NTVDMUX and the Wise64 package. `wise64.exe` remains available for direct command-line use.

The WiX installer registers the provider automatically under `HKLM\SOFTWARE\NtVdmux\Providers\10_wise64`:

| Value | Type | Data |
| :--- | :--- | :--- |
| `DisplayName` | `REG_SZ` | `Wise64 (Wise Installation System)` |
| `Version` | `REG_DWORD` | `1` |
| `Enabled` | `REG_DWORD` | `1` |
| `ProbeDll` | `REG_SZ` | `<InstallDir>\wise64.dll` |
| `ProbeExport` | `REG_SZ` | `NtvdmuxProbe` |
| `ExecuteDll` | `REG_SZ` | `<InstallDir>\wise64.dll` |
| `ExecuteExport` | `REG_SZ` | `NtvdmuxRun` |

---

## Building from Source

### Prerequisites

* **Visual Studio 2022** with the Windows SDK and the MSVC components for the target architectures. The ARM32 build uses Windows SDK `10.0.22621.0`.
* **Bazelisk**, which selects the Bazel version in `.bazelversion`
* **WiX Toolset v3** (`candle.exe` and `light.exe`, optional for `.msi` packaging)

### Compile

The build takes `ntvdmux_provider.h` from NTVDMUX's `//:provider_api` target. [`MODULE.bazel`](MODULE.bazel) pins the NTVDMUX commit.

```bat
bazelisk build --config=x64 //:wise64
bazelisk build --config=arm64 //:wise64
bazelisk build --config=arm32 //:wise64
```

### Package

The [Windows workflow](.github/workflows/build.yml) checks the PE machines, exports, and imports, then packages the binaries with WiX. Each architecture has two downloads. `wise64-<arch>.zip` contains `wise64.exe` and `wise64.dll`. The separate MSI installs both binaries.

---

## Roadmap
* [x] 16-bit NE header & Resource Table parser (`ne_parser.cpp`)
* [x] Zero-CRT RFC 1951 DEFLATE stream extractor (`inflate.h`, `wise_archive.cpp`)
* [x] Reverse-order Wise installation log cleanup (`wise_uninstall.cpp`)
* [x] Bazel targets and WiX v3 packaging for x64, ARM64, and ARM32
* [ ] Full `WiseScript.bin` opcode interpreter (real filenames, registry keys, INI edits, and shortcuts)
