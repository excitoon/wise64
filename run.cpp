#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <win32_rt.h>
#include <ntvdmux_provider.h>
#include <ne_parser.h>

bool IsWiseInstallerView(const uint8_t * view, size_t size, size_t img_end);
uint32_t RunWiseInstall(const wchar_t * exe_path, const wchar_t * dest_dir, bool extract_only, bool silent);
bool IsWiseLogFile(const wchar_t * path);
uint32_t RunWiseUninstall(const wchar_t * log_path, const wchar_t * working_dir, bool silent);

namespace
{

bool IsPathSeparator(wchar_t value)
{
    return value == L'\\' || value == L'/';
}

bool IsFullPath(const wchar_t * path)
{
    return (IsPathSeparator(path[0]) && IsPathSeparator(path[1])) ||
        (path[0] && path[1] == L':' && IsPathSeparator(path[2]));
}

bool NormalizePath(const wchar_t * path, wchar_t * output)
{
    const DWORD length = GetFullPathNameW(path, MAX_PATH, output, nullptr);
    return length && length < MAX_PATH && IsFullPath(output);
}

} // namespace

bool ResolveWisePath(const wchar_t * path, const wchar_t * working_dir, wchar_t * output)
{
    if (!path || !path[0])
    {
        return false;
    }

    wchar_t combined[2 * MAX_PATH];
    if (!IsFullPath(path))
    {
        if (!working_dir || !IsFullPath(working_dir))
        {
            return false;
        }

        auto base_length = static_cast<size_t>(lstrlenW(working_dir));
        if (IsPathSeparator(path[0]))
        {
            const wchar_t * root_end = PathSkipRootW(working_dir);
            if (!root_end)
            {
                return false;
            }
            base_length = static_cast<size_t>(root_end - working_dir);
            ++path;
        }
        else if (path[1] == L':')
        {
            const wchar_t path_drive[] = {path[0], L'\0'};
            const wchar_t cwd_drive[] = {working_dir[0], L'\0'};
            if (working_dir[1] != L':' || lstrcmpiW(path_drive, cwd_drive) != 0)
            {
                // A drive-relative path on another drive needs Windows' per-drive directory state.
                wchar_t current_dir[MAX_PATH];
                const DWORD length = GetCurrentDirectoryW(MAX_PATH, current_dir);
                return length && length < MAX_PATH && lstrcmpiW(current_dir, working_dir) == 0 &&
                    NormalizePath(path, output);
            }
            path += 2;
        }

        const auto path_length = static_cast<size_t>(lstrlenW(path));
        if (!base_length || base_length >= ARRAYSIZE(combined) - 1 ||
            path_length >= ARRAYSIZE(combined) - base_length - 1)
        {
            return false;
        }
        memcpy(combined, working_dir, base_length * sizeof(wchar_t));
        if (!IsPathSeparator(combined[base_length - 1]))
        {
            combined[base_length++] = L'\\';
        }
        memcpy(combined + base_length, path, (path_length + 1) * sizeof(wchar_t));
        path = combined;
    }

    return NormalizePath(path, output);
}

uint32_t RunWiseWithArguments(const wchar_t * target, int argc, wchar_t * const * argv, const wchar_t * working_dir)
{
    if (!target || !target[0])
    {
        return 1;
    }

    bool silent = false;
    bool extract_only = false;
    const wchar_t * dest_dir = nullptr;
    const wchar_t * positional = nullptr;
    const wchar_t * explicit_log = nullptr;
    for (int i = 0; i < argc; ++i)
    {
        const wchar_t * arg = argv[i];
        if (lstrcmpiW(arg, L"/S") == 0 || lstrcmpiW(arg, L"/A") == 0)
        {
            silent = true;
        }
        else if (lstrcmpiW(arg, L"--extract") == 0)
        {
            extract_only = true;
        }
        else if ((lstrcmpiW(arg, L"/D") == 0 || lstrcmpiW(arg, L"--dir") == 0) && i + 1 < argc)
        {
            dest_dir = argv[++i];
        }
        else if (arg[0])
        {
            if (!positional)
            {
                positional = arg;
            }
            if (PathMatchSpecW(arg, L"*.log"))
            {
                explicit_log = arg;
            }
        }
    }

    if (!extract_only && explicit_log)
    {
        target = explicit_log;
    }
    wchar_t target_path[MAX_PATH];
    if (!ResolveWisePath(target, working_dir, target_path))
    {
        return 1;
    }
    if (PathMatchSpecW(target_path, L"*.log"))
    {
        return RunWiseUninstall(target_path, working_dir, silent);
    }

    rt::MappedFile mf;
    if (mf.Open(target_path))
    {
        ExeImageInfo info{};
        InspectExeImage(mf.view, mf.size, info);
        if (info.image_end_offset > 0 && IsWiseInstallerView(mf.view, mf.size, info.image_end_offset))
        {
            if (!dest_dir && extract_only)
            {
                dest_dir = positional;
            }
            wchar_t destination[MAX_PATH];
            if (dest_dir && dest_dir[0])
            {
                if (!ResolveWisePath(dest_dir, working_dir, destination))
                {
                    return 1;
                }
                return RunWiseInstall(target_path, destination, extract_only, silent);
            }
            return RunWiseInstall(target_path, nullptr, extract_only, silent);
        }
    }

    if (PathRemoveFileSpecW(target_path) && PathAppendW(target_path, L"INSTALL.LOG") && IsWiseLogFile(target_path))
    {
        return RunWiseUninstall(target_path, working_dir, silent);
    }
    return 1;
}

extern "C" __declspec(dllexport) uint32_t __stdcall NtvdmuxRun(
    const wchar_t * target_path,
    const wchar_t * effective_args,
    const wchar_t * working_dir
)
{
    if (!effective_args || !effective_args[0])
    {
        return RunWiseWithArguments(target_path, 0, nullptr, working_dir);
    }

    constexpr wchar_t prefix[] = L"wise64.exe ";
    constexpr size_t prefix_length = ARRAYSIZE(prefix) - 1;
    const auto length = static_cast<size_t>(lstrlenW(effective_args));
    if (length >= 32767 - prefix_length)
    {
        return 1;
    }
    wchar_t * command_line = rt::ZAlloc<wchar_t>(prefix_length + length + 1);
    if (!command_line)
    {
        return 1;
    }
    memcpy(command_line, prefix, prefix_length * sizeof(wchar_t));
    memcpy(command_line + prefix_length, effective_args, (length + 1) * sizeof(wchar_t));
    int argc = 0;
    LPWSTR * argv = CommandLineToArgvW(command_line, &argc);
    rt::ZFree(command_line);
    if (!argv)
    {
        return 1;
    }

    const uint32_t rc = RunWiseWithArguments(target_path, argc - 1, argv + 1, working_dir);
    LocalFree(argv);
    return rc;
}
