# GLBSSTUB bootstrap

`GLBSSTUB` is the 16-bit launcher in the two Wise Installation System packages described in [SCRIPT.md](SCRIPT.md). It opens the installer, inflates its script into memory, and loads the Win16 installer runtime. This note uses the executable headers, instruction bytes, import and export tables, and locally inflated streams as evidence. Alternate branches are described from their instructions. The installers were inspected without running them.

Unless marked with `+`, offsets are hexadecimal file offsets in the bootstrap. `DS:` and `SS:` identify addresses in the running program. Sizes in the sample table are decimal unless they start with `0x`.

## 1. Executable layout and entry points

The MZ header leads to a Windows New Executable (NE) header at `0x400`. The bootstrap's 14,288-byte image ends at `0x37d0`. NE code segment 1 starts at `0x4d0`, data segment 2 at `0x3140`, and the last icon resource occupies `0x34e0`–`0x37cf`. The initial overlay offset is also stored as a 32-bit value at `DS:0x0010` (file `0x3150`). The NE import table names `KERNEL`, `USER`, and `GDI`. [Microsoft's NE format description](https://msarchive.pcjs.org/mspl13/msdos/encyclopedia/appendix-k/), [Microsoft SDK Knowledge Base article Q65122](https://jeffpar.github.io/kbarchive/kb/065/Q65122/)

The two samples have identical bootstrap bytes outside the final icon. The local `GLBSSTUB_full.exe` is the full bootstrap from sample A. The 13,481-byte `GLBSSTUB.EXE` ends at `0x34a9` and is a truncated prefix of that image.

- **DOS entry.** MZ `CS:IP` starts at file `0x200`. The code checks the Windows environment with `INT 2Fh` at `0x223` and `0x22e`. One branch searches `PATH` for `WIN.COM` (`0x256`–`0x2a5`), constructs a command tail from the installer path and DOS arguments, and calls DOS `EXEC` (`INT 21h`, `AX=4b00h`) at `0x322`. Other branches print a message asking for Windows 3.1 or later or asking the user to start the file from Windows, then exit.
- **Windows entry.** NE `CS:IP` is `0001:0018` (file `0x4e8`). Startup calls `InitTask` at `0x4eb`, `GetVersion` at `0x51f`, `WaitEvent` at `0x556`, and `InitApp` at `0x55f`. The startup wrapper at `0x59c` calls the installer's main function at `0x5b3`, with target `0x100e`.

The NE export `___EXPORTEDSTUB` is ordinal 1 at `0001:0624` (file `0x0af4`). It clears `AX` and returns with `retf`. The installer path starts at the NE entry point above.

## 2. Open the overlay and set up the window

Main checks for a leading `/S` or `/s` at `0x101c`–`0x1035` and sets a flag used by the window setup. It obtains its file path with `GetModuleFileName` at `0x1042`. A command-tail branch at `0x1053`–`0x10b0` looks for `0x7f`, terminates the forwarded tail there, adds a decimal displacement to the initial overlay offset, and substitutes a path from the remainder of the tail. The code opens the chosen path via `_lopen` at `0x10bd` and seeks to the overlay via `_llseek` at `0x10f1`.

The `_lread` call at `0x1101` reads the external engine name length. Both samples have length zero. The nonzero branch at `0x110c`–`0x116c` reads the filename and a 32-bit expected file size, opens the named file, and checks its length by seeking to the end. On open or length failure, that branch clears the name buffer. The original length field still selects the external-engine branch later.

| Read call | Bytes | Destination | Role |
| --- | ---: | --- | --- |
| `0x1176` | 4 | `DS:0x03bc` | Package flags. Bit `0x08` of the low byte selects a window style. The low two bits contribute to show and sizing behavior. |
| `0x1185` | 12 | `DS:0x038a` | Six words used by the window's color and palette code. |
| `0x1194` | 8 | `DS:0x03fc` | Bootstrap configuration. |
| `0x11a3` | 56 | `DS:0x03c4` | Sizes and additional configuration. The first three 32-bit values are the inflated script size and the stored script and engine spans. |

When present, the expected installer size at `DS:0x03f8` is compared against the end-of-file position at `0x1246`–`0x124e`. The corresponding overlay field is at `+0x4d` in both samples. See [the container layout](SCRIPT.md#overlay-header) for the disk offsets.

The bootstrap registers window class `GLBSInstall` via `RegisterClass` at `0x150a` on the first instance and creates the window via `CreateWindow` at `0x1548`. Package flags and the `/S` flag affect how it shows or sizes the window, including branches through `ShowWindow` at `0x15c9` and `SetWindowPos` at `0x15be` or `0x15f2`. Its window procedure starts at `0x162a` and handles `WM_PAINT` through `BeginPaint` at `0x16c8` and `EndPaint` at `0x180c`. The paint code can draw a color background or delegate drawing to the loaded engine's `DisplayGraphics` callback at `0x1800`.

## 3. Inflate the script and engine

The bootstrap provides its decoder to the runtime via a far procedure pointer created at `0x125a`. The decoder's entry at `0x2bcc` accepts the source handle, stored span, and either an output handle or a memory destination. The per-block routine at `0x1bd6` reads the one-bit `BFINAL` and two-bit `BTYPE` fields. At `0x1c5f`–`0x1c76`, it dispatches stored, fixed-Huffman, and dynamic-Huffman blocks and rejects type 3. The sample flag values select the path that reads a four-byte trailer at `0x2d4b` and compares its two words with the accumulated CRC at `0x2d57` and `0x2d5c`. [RFC 1951](https://www.rfc-editor.org/rfc/rfc1951)

The alternate path selected by package flag `0x100` reads ZIP-style local header fields. At `0x2c3b`–`0x2c79` it seeks to `+0x0e` in the input record, reads 16 bytes, takes the expected CRC from the first four, and skips the filename length from that header. This path uses the header CRC instead of reading a separate four-byte trailer after DEFLATE. Neither sample selects this branch. The input refill path at `0x2b45`–`0x2b9b` also calls the engine's `DiskPrompt` if a read fails and the callback is available, then repositions and retries.

The first call at `0x12c6` passes the script span and targets the allocated script buffer. On the embedded-engine branch, a helper at `0x191a` obtains the Windows directory and generates a `~GLC%04x.TMP` name. The bootstrap creates and reopens that file via `_lcreat` and `_lopen` at `0x12ec` and `0x12ff`. It passes that handle and the engine span to the same decoder at `0x1320`, then closes the handle at `0x1326`.

Both samples were checked by inflating the raw streams and calculating the CRC32 over each inflated result. Stored spans include their four-byte trailers. The two inflated engine DLLs are byte-identical and have CRC32 `0xd821855a` and SHA-256 `70728a25533eccadb5da0fff0b171e95ce97331e3f8cc9736c9fad4d48c7d5b2`.

| Field | Sample A | Sample B |
| --- | ---: | ---: |
| Package flags | `0x000d2c28` | `0x000f2c2a` |
| Total installer size | 11,220,059 | 1,226,922 |
| Script start relative to overlay | `+0x51` | `+0x51` |
| Script stored span | `0x7360` | `0x19c1` |
| Script inflated size | 159,314 | 21,176 |
| Script CRC32 | `0x629f5cb9` | `0xbf59a72b` |
| Engine start relative to overlay | `+0x73b1` | `+0x1a12` |
| Engine stored span | `0xe4b7` | `0xe4b7` |
| Engine inflated size | 104,688 | 104,688 |

## 4. Call the runtime and clean up

`LoadLibrary` at `0x134d` receives the temporary DLL path or the external name checked earlier. For a return value of at least `0x20`, the bootstrap looks up six exports by name with `GetProcAddress`. The embedded `WISE0001` NE DLL's export table contains all six names. The presence of a `WiseMain` pointer controls the handoff at `0x13d1`–`0x13d8`.

| Symbol | Lookup in bootstrap | Engine ordinal | Saved far pointer |
| --- | --- | ---: | --- |
| `WiseMain` | `0x1363` | 10 | `DS:0x043c` |
| `UpdateScreen` | `0x1376` | 41 | `DS:0x0424` |
| `DisplayGraphics` | `0x1389` | 33 | `DS:0x0396` |
| `DiskPrompt` | `0x139c` | 38 | `DS:0x0370` |
| `FileWrite` | `0x13af` | 42 | `DS:0x0436` |
| `HandleFtp` | `0x13c2` | 9 | `DS:0x0440` |

The arguments pushed at `0x140b`–`0x1425`, in push order, are the far pointer to bootstrap state at `DS:0x039a`, the far pointer to the command tail, the far pointer to a 32-bit result initialized to `1`, and far pointers to two 128-byte output slots at `SS:[BP-0x92]` and `SS:[BP-0x112]`. The far call at `0x1426` enters `WiseMain` at engine `0002:001e` (engine file offset `0x193e`). The engine reads the window and instance handles from state offsets `+0x00` and `+0x02`, the package flags from `+0x22`, and the inflated script pointer from `+0x6c`. It also writes `1` to the 32-bit result at engine `0002:006f`–`0002:0077`.

The bootstrap exposes the decoder through its state and calls the engine callbacks it resolves. Visible examples include `UpdateScreen` at `0x2cdb`, `DisplayGraphics` at `0x1800`, `DiskPrompt` at `0x2c0c`, `FileWrite` at `0x2ac8`, and `HandleFtp` at `0x187d`.

On return from `WiseMain`, the bootstrap saves `AX` and calls `FreeLibrary` at `0x1430`. The cleanup path performs global memory cleanup through `0x1ba2`, deletes the temporary engine when the embedded branch was selected (call at `0x1444`), and deletes the palette if present. It can call `ExitWindows` at `0x146e` if the 32-bit result differs from `1`. A nonempty first output slot requests a further action. If the second slot is empty, the bootstrap passes the first to `WinExec` at `0x149c` with show value `5`. If both are nonempty, it passes them to `ExitWindowsExec` at `0x148d`. These branches depend on the engine's returned values.

The NE import ordinals used for the API names can be checked against Wine's Win16 export definitions. [KERNEL](https://github.com/wine-mirror/wine/blob/master/dlls/krnl386.exe16/krnl386.exe16.spec), [USER](https://github.com/wine-mirror/wine/blob/master/dlls/user.exe16/user.exe16.spec), [GDI](https://github.com/wine-mirror/wine/blob/master/dlls/gdi.exe16/gdi.exe16.spec)

## Runtime coverage to establish

The two samples define the MVP scope and cover the embedded-engine layout and raw DEFLATE with CRC trailers. The full compatibility matrix includes packages with an external engine, ZIP-style records, and media continuation. Compare the original window and command-tail behavior, the messages after failed size or CRC checks, and the cleanup and follow-up actions requested by the engine. A separate trace inside `WISE0001` is needed to validate the wizard, script actions, and the conditions under which it requests those follow-up actions.
