# Wise Installation System 5.x/6.x Binary & Script Format (`WiseScript.bin`)

This document describes the container layout and bytecode instruction set of 16/32-bit hybrid Wise Installation System 5.x/6.x packages. Two sample installers compiled in July–October 1998 were parsed through EOF, covering 12,349 bytecode instructions in total.

---

## 1. Executable Container & Overlay Layout

The two Wise 5.x/6.x installers have a compressed overlay immediately after the 16-bit NE executable `GLBSSTUB`. See [GLBSSTUB](GLBSSTUB.md) for the bootstrap and its runtime handoff.

### Finding the Overlay Start (`image_end_offset`)

1. Read `e_lfanew` (`uint32_t` at `0x3c`) to locate the `NE` header (bytes `4e 45`).
2. Compute the maximum file offset across:
   * Every segment in the **NE Segment Table** (`(sector << align_shift) + real_length`).
   * Every resource in the **NE Resource Table** (`(offset + length) << rsrc_shift`), including the trailing setup icon.
   * The **Non-Resident Name Table** (`nonres_name_off + nonres_name_len`).
3. On `GLBSSTUB`, the NE image ends cleanly at **`0x37d0`**, where the Wise overlay begins immediately.

### Overlay Header

Offsets below are relative to the overlay start at file offset `0x37d0`. Both samples have a zero external DLL name length.

| Offset | Bytes | Field |
| :--- | ---: | :--- |
| `+0x00` | 1 | External DLL name length. The nonzero branch reads that many name bytes and a 4-byte expected file size before the fields below. |
| `+0x01` | 4 | Package flags. |
| `+0x05` | 12 | Color configuration for the bootstrap window. |
| `+0x11` | 8 | Additional bootstrap configuration. |
| `+0x19` | 56 | Bootstrap sizes and configuration block. Known fields appear below. |
| `+0x19` | 4 | Inflated script size. |
| `+0x1d` | 4 | Stored script span, including its 4-byte CRC32. |
| `+0x21` | 4 | Stored engine DLL span, including its 4-byte CRC32. |
| `+0x4d` | 4 | Expected total installer file size in these samples. |
| `+0x51` | variable | Start of the raw RFC 1951 DEFLATE streams. Each stream has a 4-byte little-endian CRC32 trailer. |

- **Stream 0** contains `WiseScript.bin`, including its global string table and bytecode.
- **Stream 1** contains the embedded 104,688-byte Win16 NE runtime DLL. The bootstrap loads it and calls `WiseMain`.
- **Later streams** contain helper binaries, dialog templates, and application files referenced by the script.

---

## 2. `WiseScript.bin` Structure

`WiseScript.bin` consists of two contiguous regions with zero padding between sections:

### A. Fixed Header & Global String Table (`0x0000` .. Bytecode Start)

* `0x00` (`uint16_t`): Script format version tag (`0x0014`).
* `0x02..0x12` (`17` bytes): Global flags, language count, and 32-bit Unix build timestamp at `0x0f` (`0x35b3c942` = July 21, 1998).
* `0x13`+: Null-terminated (`\0`) global strings:
  1. Installation log path (`"%MAINDIR%\\INSTALL.LOG\0"`)
  2. Default UI font name (`"MS Sans Serif\0"`) + font metadata (`8` bytes)
  3. Localized runtime error messages (`"The file '%s' could not be opened..."`, `"Abort"`, `"Retry"`, `"Ignore"`, ending with `"Please rerun this installation from an administrators account.\0"`).

### B. Bytecode Instruction Stream

Immediately following the final null byte of the `"administrators account.\0"` string, instructions are packed sequentially until EOF. The first instruction starts at `0x08bd` in one sample and `0x08a9` in the other.

* All integer fields are **little-endian**.
* Multi-operand string arguments inside `0x09` actions are packed into a single null-terminated C-string separated by **`0x7f` (`DEL`)**.
* Stream offsets (`deflate_start` / `deflate_end`) in `0x00`, `0x14`, and `0x24` are relative to the start of the overlay's DEFLATE payload area.

---

## 3. Complete Bytecode Opcode Reference

The 16 opcodes observed in the two samples appear below in ascending byte order (`0x00`..`0x24`).

#### `0x00` — `InstallFile` (Standard File Copy)

Extracts a compressed payload stream from the overlay and writes it to disk.

* `+0x00` (`1` byte): `0x00`
* `+0x01` (`2` bytes): `flags` (`uint16_t`)
* `+0x03` (`4` bytes): `deflate_start` (`uint32_t`)
* `+0x07` (`4` bytes): `deflate_end` (`uint32_t`)
* `+0x0b` (`2` bytes): `dos_date` (`uint16_t`)
* `+0x0d` (`2` bytes): `dos_time` (`uint16_t`)
* `+0x0f` (`4` bytes): `uncompressed_size` (`uint32_t`)
* `+0x13` (`20` bytes): Reserved / zero padding (`uint8_t[20]`)
* `+0x27` (`4` bytes): `crc32` (`uint32_t`)
* `+0x2b` (var): `dest_path\0` (e.g., `"%MAINDIR%\\Programs\\sendbug.exe\0"`)
* `+var` (var): `source_desc\0`
* `+var` (var): `language_text\0`

#### `0x03` — `DisplayMessage`

Displays a Win32 message box.

* `+0x00` (`1` byte): `0x03`
* `+0x01` (`1` byte): `mb_flags` (`uint8_t`, maps to `MessageBox` icon/button style)
* `+0x02` (var): `message_text\0`
* `+var` (var): `caption_title\0`

#### `0x05` — `EditIni`

Writes one or more `Key=Value` entries into an INI section.

* `+0x00` (`1` byte): `0x05`
* `+0x01` (var): `ini_path\0`
* `+var` (var): `section_name\0`
* `+var` (var): `key_value_lines\0` (`\r\n`-separated `Key=Value` pairs)

#### `0x06` — `HelperExtract`

Extracts an internal bootstrap helper resource.

* `+0x00` (`1` byte): `0x06`
* `+0x01` (`18` bytes): Fixed bootstrap resource descriptor (`uint8_t[18]`)

#### `0x07` — `IfFileExists` (Filesystem Branch)

Starts a conditional block testing whether a file or directory exists.

* `+0x00` (`1` byte): `0x07`
* `+0x01` (`1` byte): `flags` (`uint8_t`)
* `+0x02` (var): `target_path\0`
* `+var` (var): `str2\0`
* `+var` (var): `str3\0`

#### `0x08` — `EndIf` / `ExitInstall`

Closes a conditional block or aborts/exits installation.

* `+0x00` (`1` byte): `0x08`
* `+0x01` (`1` byte): `mode` (`0x00` = close `If` block; `0x01` = abort/exit installation)

#### `0x09` — `ScriptAction` or `CallDll`

Dispatches in one of two formats depending on whether byte `+0x03` is `'f'` (`0x66`):

1. **Built-in Script Action (`data[pos + 3] == 'f'`):**
   * `+0x00` (`1` byte): `0x09`
   * `+0x01` (`2` bytes): `sub_flags` (`uint16_t`)
   * `+0x03` (var): `func_id\0` (e.g., `"f8"`, `"f9"`, `"f12"`, `"f16"`, `"f19"`, `"f23"`, `"f29"`)
   * `+var` (var): `packed_args\0` (`0x7f`-delimited parameter list)
   * **Known `func_id` actions:**
     * `f8` — Read INI value into variable (`flags\x7fVAR\x7fini_path\x7fsection\x7fkey\x7fdefault`)
     * `f9` — Read Registry value into variable (`flags\x7fVAR\x7fsubkey\x7fdefault\x7fvalue_name`)
     * `f12` — Set installer flag / internal state
     * `f16` — Set variable (`flags\x7fVAR\x7fvalue`)
     * `f19` — Get system / file information (`flags\x7fpath\x7fprompt_or_extra`)
     * `f23` — Check disk space & component sizing
     * `f29` — Wizard / component state update

2. **External DLL Call (`data[pos + 3] != 'f'`):**
   * `+0x00` (`1` byte): `0x09`
   * `+0x01` (`1` byte): `call_flags` (`uint8_t`, e.g., `0x00` or `0x03`)
   * `+0x02` (var): `dll_path\0` (e.g., `"%MPWISE%\0"`, `"%TEMP%\\%W32INST_PATH_%\0"`)
   * `+var` (var): `export_name\0` (e.g., `"IsMplayerClientRunning\0"`, `"ShellLink\0"`)
   * `+var` (var): `arg_string\0` (`0x7f`-delimited arguments passed to the DLL function)

#### `0x0a` — `EditRegistry`

Creates a registry key and writes a value.

* `+0x00` (`1` byte): `0x0a`
* `+0x01` (`2` bytes): `root_and_flags` (`uint16_t`, e.g., `0x0000` = `HKEY_CLASSES_ROOT`)
* `+0x03` (var): `subkey_path\0`
* `+var` (var): `value_data\0`
* `+var` (var): `value_name\0` (empty string `""` writes the `(Default)` value)

#### `0x0c` — `IfCond` (Variable Comparison Branch)

Starts a conditional block comparing `%VAR%` against `value`.

* `+0x00` (`1` byte): `0x0c`
* `+0x01` (`1` byte): `flags` (`0x00` = equals `==`, `0x01` = not equals `!=`)
* `+0x02` (var): `var_name\0` (without `%` delimiters, e.g., `"MAINDIR\0"`)
* `+var` (var): `compare_value\0`

#### `0x0d` — `Else`

* `+0x00` (`1` byte): `0x0d` (0 operand bytes; switches active branch of preceding `0x0c` or `0x07`)

#### `0x11` — `MakeDir`

Creates a directory (and parent directories as needed).

* `+0x00` (`1` byte): `0x11`
* `+0x01` (var): `dir_path\0`

#### `0x14` — `CustomDialog`

Inflates and displays a custom wizard dialog screen from the overlay.

* `+0x00` (`1` byte): `0x14`
* `+0x01` (`4` bytes): `deflate_start` (`uint32_t`)
* `+0x05` (`4` bytes): `deflate_end` (`uint32_t`)
* `+0x09` (`4` bytes): `uncompressed_size` (`uint32_t`)
* `+0x0d` (var): `result_var\0` (e.g., `"DISPLAY\0"`)
* `+var` (var): `dialog_title\0`

#### `0x16` — `SpecialVar`

Initializes a Wise runtime temporary path/variable (`W32INST_PATH_`).

* `+0x00` (`1` byte): `0x16`
* `+0x01` (var): `var_name\0`
* `+var` (var): `extra\0`

#### `0x1b` — `NopPad`

* `+0x00` (`1` byte): `0x1b` (0 operand bytes; 1-byte alignment/padding instruction)

#### `0x1e` — `EndBlock`

* `+0x00` (`1` byte): `0x1e`
* `+0x01` (`2` bytes): `block_id` (`uint16_t`, e.g., `0x0001` marking end of bootstrap extraction)

#### `0x24` — `InstallFileEx` (Bootstrap / Temporary File Copy)

Extended file extraction record used at startup to unpack temporary helper binaries (`%TEMP%\%W32INST_PATH_%`).

* `+0x00` (`1` byte): `0x24`
* `+0x01` (`5` bytes): Extended flags (`uint8_t[5]`)
* `+0x06` (`4` bytes): `deflate_start` (`uint32_t`)
* `+0x0a` (`4` bytes): `deflate_end` (`uint32_t`)
* `+0x0e` (`4` bytes): `uncompressed_size` (`uint32_t`)
* `+0x12` (`20` bytes): Reserved / zero padding (`uint8_t[20]`)
* `+0x26` (`4` bytes): `crc32` (`uint32_t`)
* `+0x2a` (var): `dest_path\0`
* `+var` (var): `str2\0`
* `+var` (var): `str3\0`

## 4. Built-in `0x09` Script Functions (`f*`)

When opcode `0x09` executes an internal script action (`func_id` starting with `'f'`), `packed_args` is split on `0x7f`:

| Function ID | Name | Argument Format (`0x7f`-delimited) | Behavior |
| :--- | :--- | :--- | :--- |
| **`f8`** | `ReadIniValue` | `flags\x7fVAR\x7fini_path\x7fsection\x7fkey\x7fdefault` | Reads `[section] key` from `ini_path` into `%VAR%` (falls back to `default`). |
| **`f9`** | `ReadRegistry` | `flags\x7fVAR\x7fsubkey\x7fdefault\x7fvalue_name` | Reads registry value into `%VAR%` (falls back to `default`). |
| **`f11`** | `GetSpecialFolder` | `VAR` | Populates `%VAR%` with system folder path (e.g., `WINSYS32` → `C:\Windows\System32`). |
| **`f12`** | `SetInstallerFlag` | `flag_id\x7f` | Sets internal Wise runtime state flag (e.g., `187`). |
| **`f16`** | `SetVariable` | `flags\x7fVAR\x7fvalue` | Expands `%...%` tokens in `value` and assigns `%VAR%`. |
| **`f19`** | `GetSystemInfo` | `flags\x7fpath\x7fprompt_or_extra\x7f` | Queries file/system presence or prompts user if an existing installation is detected. |
| **`f22`** | `FindFile` | `flags\x7fVAR\x7ffilename\x7fdefault\x7fsearch_dir\x7f` | Searches `search_dir` for `filename` and stores the path in `%VAR%`. |
| **`f23`** | `CheckDiskSpace` | `flags\x7fmin_bytes\x7f...\t...` | Validates required free disk space and component size tables. |
| **`f25`** | `WriteInstallLog` | `flags\x7flog_path\x7flog_line\x7f...` | Appends a custom directive line (e.g., `Execute Path: ...`) to `%UNWISELOG%` (`INSTALL.LOG`). |
| **`f29`** | `SelfRegisterOcx` | `flags\x7fmodule_path` | Loads COM/ActiveX DLL/OCX and invokes `DllRegisterServer`. |
| **`f31`** | `RunWizardLoop` | `flags\x7fDIRECTION\x7fDISPLAY\x7f...\x7fPage1\x7fPage2...` | Executes the interactive wizard page loop across the preceding `0x14` dialogs using `DIRECTION` (`N` = Next, `B` = Back) and `DISPLAY`. |

## 5. Custom Wizard Dialog Template Format (`0x14` Stream)

Each `0x14` instruction inflates a binary dialog template stream containing a **Win32 `DLGTEMPLATE` in Dialog Base Units (DLUs)**, an optional child sub-dialog (such as `"Select Destination Directory"`), and a **Control Action Binding Table**.

### A. Stream Header (`+0x00..+0x0f`, 16 bytes)

| Offset | Size | Type | Description |
| :--- | :--- | :--- | :--- |
| `+0x00` | `4` | `uint32_t` | Offset to main `DLGTEMPLATE` header (typically `0x0010`). |
| `+0x04` | `4` | `uint32_t` | Offset to custom `LOGFONT` header descriptor (e.g., `"Times New Roman"`). |
| `+0x08` | `4` | `uint32_t` | Offset to child sub-dialog `DLGTEMPLATE` (`0` if none). |
| `+0x0c` | `4` | `uint32_t` | Offset to child sub-dialog control action table (`0` if none). |

### B. Main `DLGTEMPLATE` & Control Array (`+0x10`+)

1. **Dialog Header:**
   * `style` (`uint32_t`, e.g., `0x10c800c0` = `DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_SETFONT`)
   * `control_count` (`uint16_t`)
   * `x` (`int16_t`), `y` (`int16_t`), `cx` (`int16_t`), `cy` (`int16_t`) in Dialog Base Units
   * `menu` (`uint16_t`), `window_class` (`uint16_t`), `title_id` (`uint16_t`), `point_size` (`uint16_t`), `typeface\0` (e.g., `"Helv\0"`)
2. **Control Descriptors (`18` bytes each × `control_count`):**
   * `x` (`int16_t`), `y` (`int16_t`), `cx` (`int16_t`), `cy` (`int16_t`) in Dialog Base Units
   * `ctrl_id` (`uint16_t`)
   * `style` (`uint32_t`, standard Win32 button/edit/static style flags)
   * `class_atom` (`uint32_t`):
     * `0x0080` — Button / RadioButton / CheckBox (`BS_*`)
     * `0x0081` — Edit Control (`ES_*`)
     * `0x0082` — Static Label / Frame (`SS_*`)
     * `0x0083` — ListBox (`LBS_*`)
     * `0x0085` — ComboBox (`CBS_*`)
3. **Header Font & Dialog Caption:**
   * `28`-byte `LOGFONT` block (bold title font) followed by `dialog_title\0` (e.g., `"Welcome to %APPTITLE%!\0"`).

### C. Control Action Binding Table

Immediately follows `dialog_title\0`:

* `binding_count` (`uint8_t`)
* `offsets[binding_count]` (`uint32_t[]`, relative to start of binding table)
* **Binding Records (at each offset):**
  * `action_type` (`uint8_t`):
    * `0x00` / `0x09`..`0x10` — Static text label
    * `0x02` — PushButton (`&Next >`, `< &Back`, `&Cancel`, `B&rowse...`)
    * `0x03` — RadioButton group
    * `0x06` — Edit box / Directory path input
  * `ctrl_id` (`uint16_t`, matches `ctrl_id` in the `DLGTEMPLATE` control array)
  * `flags` (`uint32_t`) + `font_index` (`uint16_t`)
  * `display_text\0` (supports `%VAR%` expansion and `&` mnemonic accelerators)
  * `target_var\0` (Wise variable updated on click/change, e.g., `"DIRECTION"`, `"INSTALLTYPE"`, `"MAINDIR"`)
  * `assigned_value\0` (value written to `target_var`, e.g., `"N"`, `"B"`, `"%MAINDIR%"`)
