#include <windows.h>
#include <shellapi.h>
#include <win32_rt.h>
#include <ntvdmux_provider.h>

uint32_t RunWiseWithArguments(const wchar_t * target, int argc, wchar_t * const * argv, const wchar_t * working_dir);

extern "C" int32_t __stdcall NtvdmuxProbe(NTVDMUX_PROBE_CTX * ctx);

extern "C" void WINAPI EntryPoint()
{
    int argc = 0;
    LPWSTR * argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc < 2)
    {
        MessageBoxW(
            nullptr,
            L"Usage:\n"
            L"  wise64.exe <setup.exe> [/D <dir>] [/S]\n"
            L"  wise64.exe --extract <setup.exe> <out_dir>\n"
            L"  wise64.exe <uninstaller.exe | log.log> [/S]",
            L"Wise64",
            MB_ICONINFORMATION
        );
        if (argv)
        {
            LocalFree(argv);
        }
        ExitProcess(1);
    }

    if (argc >= 3 && lstrcmpiW(argv[1], L"--probe") == 0)
    {
        rt::MappedFile mf;
        int32_t score = 0;
        if (mf.Open(argv[2]))
        {
            NTVDMUX_PROBE_CTX ctx{};
            ctx.abi_version = NTVDMUX_ABI_VERSION;
            ctx.struct_size = sizeof(ctx);
            ctx.target_path = argv[2];
            ctx.file_view   = mf.view;
            ctx.file_size   = mf.size;
            score = NtvdmuxProbe(&ctx);
        }
        LocalFree(argv);
        ExitProcess(static_cast<UINT>(score > 0 ? score : 0));
    }

    int target_index = 0;
    for (int i = 1; i < argc; ++i)
    {
        if (argv[i][0] != L'-' && argv[i][0] != L'/')
        {
            target_index = i;
            break;
        }
    }

    uint32_t rc = 1;
    if (target_index)
    {
        const wchar_t * target = argv[target_index];
        for (int i = target_index; i + 1 < argc; ++i)
        {
            argv[i] = argv[i + 1];
        }

        wchar_t cwd[MAX_PATH]{};
        const DWORD cwd_length = GetCurrentDirectoryW(MAX_PATH, cwd);
        if (cwd_length && cwd_length < MAX_PATH)
        {
            rc = RunWiseWithArguments(target, argc - 2, argv + 1, cwd);
        }
    }
    LocalFree(argv);
    ExitProcess(rc);
}
