#include <windows.h>
#include <shlwapi.h>
#include <win32_rt.h>
#include <ne_parser.h>
#include <inflate.h>

bool IsWiseInstallerView(const uint8_t * view, size_t size, size_t img_end)
{
    if (!view || img_end == 0 || size <= img_end + 64)
    {
        return false;
    }
    if ((size - img_end) <= 16384)
    {
        return false;
    }
    const uint8_t dll_len = view[img_end];
    if (img_end + 1 + dll_len + 24 >= size)
    {
        return false;
    }
    return rt::ContainsBytes(view, img_end, "GLBS", 4) ||
           rt::ContainsBytes(view, img_end, "Wise", 4);
}

uint32_t RunWiseInstall(const wchar_t * exe_path, const wchar_t * dest_dir, bool extract_only, bool silent)
{
    (void)extract_only;
    rt::MappedFile mf;
    if (!mf.Open(exe_path))
    {
        return 2;
    }

    ExeImageInfo info{};
    if (!InspectExeImage(mf.view, mf.size, info) || !IsWiseInstallerView(mf.view, mf.size, info.image_end_offset))
    {
        return 3;
    }

    wchar_t out_dir[MAX_PATH]{};
    if (dest_dir && dest_dir[0])
    {
        lstrcpynW(out_dir, dest_dir, MAX_PATH);
    }
    else
    {
        lstrcpynW(out_dir, exe_path, MAX_PATH);
        PathRemoveExtensionW(out_dir);
    }
    CreateDirectoryW(out_dir, nullptr);

    // Locate first raw DEFLATE stream in Wise overlay header
    const size_t start_search = info.image_end_offset + 20;
    const size_t end_search = (mf.size < info.image_end_offset + 128) ? mf.size : (info.image_end_offset + 128);
    size_t cur = 0;

    for (size_t probe = start_search; probe < end_search; ++probe)
    {
        uint8_t * test_buf = nullptr;
        size_t test_size = 0;
        size_t consumed = 0;
        if (inflate::InflateRaw(mf.view + probe, mf.size - probe, &test_buf, &test_size, &consumed) && test_size > 256)
        {
            rt::ZFree(test_buf);
            cur = probe;
            break;
        }
        if (test_buf)
        {
            rt::ZFree(test_buf);
        }
    }

    if (cur == 0)
    {
        if (!silent)
        {
            MessageBoxW(nullptr, L"Could not locate DEFLATE streams in Wise overlay.", L"Wise64", MB_ICONERROR);
        }
        return 4;
    }

    int stream_idx = 0;
    while (cur < mf.size)
    {
        uint8_t * blob = nullptr;
        size_t blob_size = 0;
        size_t consumed = 0;
        if (!inflate::InflateRaw(mf.view + cur, mf.size - cur, &blob, &blob_size, &consumed) || blob_size == 0)
        {
            break;
        }

        wchar_t file_path[MAX_PATH + 32]{};
        wsprintfW(file_path, L"%s\\stream_%03d.bin", out_dir, stream_idx);
        rt::UniqueHandle out_file(CreateFileW(file_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (out_file.Valid())
        {
            DWORD written = 0;
            WriteFile(out_file, blob, static_cast<DWORD>(blob_size), &written, nullptr);
        }

        rt::ZFree(blob);
        cur += consumed;
        if (cur + 4 <= mf.size)
        {
            cur += 4; // Skip 4-byte Wise CRC32 trailer
        }
        ++stream_idx;
    }

    if (!silent)
    {
        wchar_t msg[MAX_PATH + 128]{};
        wsprintfW(msg, L"Extracted %d Wise streams to:\n%s", stream_idx, out_dir);
        MessageBoxW(nullptr, msg, L"Wise64", MB_ICONINFORMATION);
    }
    return 0;
}
