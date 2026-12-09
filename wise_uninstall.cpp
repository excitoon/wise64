#include <windows.h>
#include <shlwapi.h>
#include <win32_rt.h>

bool ResolveWisePath(const wchar_t * path, const wchar_t * working_dir, wchar_t * output);

namespace
{
HKEY ParseRegRoot(const char * s)
{
    if (lstrcmpiA(s, "HKEY_LOCAL_MACHINE") == 0) return HKEY_LOCAL_MACHINE;
    if (lstrcmpiA(s, "HKEY_CURRENT_USER") == 0)  return HKEY_CURRENT_USER;
    if (lstrcmpiA(s, "HKEY_CLASSES_ROOT") == 0)  return HKEY_CLASSES_ROOT;
    if (lstrcmpiA(s, "HKEY_USERS") == 0)         return HKEY_USERS;
    return HKEY_LOCAL_MACHINE;
}
} // namespace

bool IsWiseLogFile(const wchar_t * path)
{
    rt::UniqueHandle h(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
    if (!h.Valid())
    {
        return false;
    }
    uint8_t buf[256]{};
    DWORD rd = 0;
    return ReadFile(h, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0 &&
        rt::ContainsBytes(buf, rd, "***  Installation Started", 25);
}

uint32_t RunWiseUninstall(const wchar_t * log_path, const wchar_t * working_dir, bool silent)
{
    rt::UniqueHandle h(CreateFileW(log_path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
    if (!h.Valid())
    {
        if (!silent)
        {
            MessageBoxW(nullptr, L"Could not open installation log.", L"Wise64", MB_ICONERROR);
        }
        return 2;
    }

    const DWORD fsize = GetFileSize(h, nullptr);
    if (fsize == INVALID_FILE_SIZE || fsize == 0 || fsize > 16 * 1024 * 1024)
    {
        return 2;
    }

    char * buf = rt::ZAlloc<char>(fsize + 1);
    DWORD rd = 0;
    ReadFile(h, buf, fsize, &rd, nullptr);
    buf[rd] = '\0';

    if (!silent)
    {
        if (MessageBoxW(nullptr, L"Remove this application using Wise64?",
                        L"Wise64 Uninstall", MB_YESNO | MB_ICONQUESTION) != IDYES)
        {
            rt::ZFree(buf);
            return 0;
        }
    }

    size_t cap = 256;
    size_t count = 0;
    char ** lines = rt::ZAlloc<char *>(cap);
    for (char * p = buf; *p;)
    {
        if (count == cap)
        {
            const size_t new_cap = cap * 2;
            char ** grown = rt::ZAlloc<char *>(new_cap);
            memcpy(grown, lines, count * sizeof(char *));
            rt::ZFree(lines);
            lines = grown;
            cap = new_cap;
        }
        lines[count++] = p;
        while (*p && *p != '\r' && *p != '\n')
        {
            ++p;
        }
        while (*p == '\r' || *p == '\n')
        {
            *p++ = '\0';
        }
    }

    auto * line_root = rt::ZAlloc<HKEY>(count);
    auto * line_key  = rt::ZAlloc<const char *>(count);
    HKEY cur_root = HKEY_LOCAL_MACHINE;
    const char * cur_key = "";

    for (size_t i = 0; i < count; ++i)
    {
        if (rt::StartsWith(lines[i], "RegDB Root: ", 12))
        {
            cur_root = ParseRegRoot(lines[i] + 12);
        }
        else if (rt::StartsWith(lines[i], "RegDB Key: ", 11))
        {
            cur_key = lines[i] + 11;
        }
        line_root[i] = cur_root;
        line_key[i]  = cur_key;
    }

    wchar_t path[MAX_PATH];
    wchar_t absolute[MAX_PATH];
    for (size_t idx = count; idx > 0; --idx)
    {
        const size_t i = idx - 1;
        const char * ln = lines[i];

        if (rt::StartsWith(ln, "File Copy: ", 11))
        {
            if (MultiByteToWideChar(CP_ACP, 0, ln + 11, -1, path, ARRAYSIZE(path)) &&
                ResolveWisePath(path, working_dir, absolute))
            {
                SetFileAttributesW(absolute, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(absolute);
            }
        }
        else if (rt::StartsWith(ln, "Made Dir: ", 10))
        {
            if (MultiByteToWideChar(CP_ACP, 0, ln + 10, -1, path, ARRAYSIZE(path)) &&
                ResolveWisePath(path, working_dir, absolute))
            {
                RemoveDirectoryW(absolute);
            }
        }
        else if (rt::StartsWith(ln, "RegDB Val: ", 11) && line_key[i][0])
        {
            wchar_t wkey[512]{};
            wchar_t wval[256]{};
            MultiByteToWideChar(CP_ACP, 0, line_key[i], -1, wkey, 512);
            MultiByteToWideChar(CP_ACP, 0, ln + 11, -1, wval, 256);
            HKEY hk = nullptr;
            if (RegOpenKeyExW(line_root[i], wkey, 0, KEY_SET_VALUE | KEY_WOW64_32KEY, &hk) == ERROR_SUCCESS)
            {
                RegDeleteValueW(hk, wval);
                RegCloseKey(hk);
            }
            if (RegOpenKeyExW(line_root[i], wkey, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hk) == ERROR_SUCCESS)
            {
                RegDeleteValueW(hk, wval);
                RegCloseKey(hk);
            }
        }
        else if (rt::StartsWith(ln, "RegDB Key: ", 11))
        {
            wchar_t wkey[512]{};
            MultiByteToWideChar(CP_ACP, 0, ln + 11, -1, wkey, 512);
            RegDeleteKeyExW(line_root[i], wkey, KEY_WOW64_32KEY, 0);
            RegDeleteKeyExW(line_root[i], wkey, KEY_WOW64_64KEY, 0);
        }
    }

    DeleteFileW(log_path);
    if (!silent)
    {
        MessageBoxW(nullptr, L"Uninstallation completed.", L"Wise64 Uninstall", MB_ICONINFORMATION);
    }

    rt::ZFree(line_key);
    rt::ZFree(line_root);
    rt::ZFree(lines);
    rt::ZFree(buf);
    return 0;
}
