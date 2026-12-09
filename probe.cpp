#include <windows.h>
#include <shlwapi.h>
#include <win32_rt.h>
#include <ntvdmux_provider.h>
#include <ne_parser.h>

bool IsWiseInstallerView(const uint8_t * view, size_t size, size_t img_end);
bool IsWiseLogFile(const wchar_t * path);

extern "C" __declspec(dllexport) int32_t __stdcall NtvdmuxProbe(NTVDMUX_PROBE_CTX * ctx)
{
    if (!ctx || ctx->struct_size != sizeof(*ctx) || ctx->abi_version != NTVDMUX_ABI_VERSION ||
        !ctx->file_view || !ctx->target_path)
    {
        return 0;
    }

    ExeImageInfo info{};
    if (!InspectExeImage(ctx->file_view, ctx->file_size, info) || info.exe_type != 0x454e)
    {
        return 0;
    }

    if (info.image_end_offset > 0 && IsWiseInstallerView(ctx->file_view, ctx->file_size, info.image_end_offset))
    {
        lstrcpynW(ctx->match_reason, L"Wise Installation System package", 256);
        return 96;
    }

    wchar_t sib_log[MAX_PATH]{};
    lstrcpynW(sib_log, ctx->target_path, MAX_PATH);
    PathRemoveFileSpecW(sib_log);
    PathAppendW(sib_log, L"INSTALL.LOG");

    const bool has_sib_log = IsWiseLogFile(sib_log);
    const bool is_unwise_mod = (lstrcmpiA(info.ne_module_name, "UNWISE") == 0);
    const bool has_sig = rt::ContainsBytes(ctx->file_view, ctx->file_size, "INSTALL.LOG", 11) ||
                         rt::ContainsBytes(ctx->file_view, ctx->file_size, "WiseUninst", 10);

    if (is_unwise_mod && has_sib_log)
    {
        lstrcpynW(ctx->match_reason, L"Wise uninstaller + sibling log", 256);
        return 96;
    }
    if (is_unwise_mod || (has_sig && has_sib_log))
    {
        lstrcpynW(ctx->match_reason, L"Wise uninstaller signature", 256);
        return 90;
    }
    return 0;
}
