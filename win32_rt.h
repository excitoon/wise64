#pragma once
#include <windows.h>
#include <stdint.h>
#include <stddef.h>

namespace rt
{

template <typename T>
T * ZAlloc(size_t count = 1)
{
    return static_cast<T *>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(T) * count));
}

inline void ZFree(void * ptr)
{
    if (ptr)
    {
        HeapFree(GetProcessHeap(), 0, ptr);
    }
}

struct UniqueHandle
{
    HANDLE h = INVALID_HANDLE_VALUE;

    UniqueHandle() = default;

    explicit UniqueHandle(HANDLE handle) : h(handle)
    {
    }

    ~UniqueHandle()
    {
        if (Valid())
        {
            CloseHandle(h);
        }
    }

    UniqueHandle(const UniqueHandle &) = delete;

    UniqueHandle & operator=(const UniqueHandle &) = delete;

    bool Valid() const
    {
        return h != nullptr && h != INVALID_HANDLE_VALUE;
    }

    operator HANDLE() const
    {
        return h;
    }
};

struct MappedFile
{
    UniqueHandle file;
    UniqueHandle mapping;
    const uint8_t * view = nullptr;
    size_t size = 0;

    bool Open(const wchar_t * path)
    {
        file.h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (!file.Valid())
        {
            return false;
        }
        DWORD hi = 0;
        DWORD lo = GetFileSize(file.h, &hi);
        if (lo == INVALID_FILE_SIZE && GetLastError() != NO_ERROR)
        {
            return false;
        }
        const uint64_t file_size = (static_cast<uint64_t>(hi) << 32) | lo;
        if (file_size > SIZE_MAX)
        {
            return false;
        }
        size = static_cast<size_t>(file_size);
        if (size == 0)
        {
            return true;
        }
        mapping.h = CreateFileMappingW(file.h, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!mapping.Valid())
        {
            return false;
        }
        view = static_cast<const uint8_t *>(MapViewOfFile(mapping.h, FILE_MAP_READ, 0, 0, 0));
        return view != nullptr;
    }

    ~MappedFile()
    {
        if (view)
        {
            UnmapViewOfFile(view);
        }
    }
};

inline bool StartsWith(const char * s, const char * prefix, size_t len)
{
    for (size_t i = 0; i < len; ++i)
    {
        if (s[i] != prefix[i])
        {
            return false;
        }
    }
    return true;
}

inline bool ContainsBytes(const uint8_t * hay, size_t hay_len, const char * needle, size_t n_len)
{
    if (!hay || hay_len < n_len)
    {
        return false;
    }
    for (size_t i = 0; i + n_len <= hay_len; ++i)
    {
        size_t j = 0;
        while (j < n_len && hay[i + j] == static_cast<uint8_t>(needle[j]))
        {
            ++j;
        }
        if (j == n_len)
        {
            return true;
        }
    }
    return false;
}

} // namespace rt
