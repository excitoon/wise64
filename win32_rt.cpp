#include <stdint.h>
#include <stddef.h>
#include <string.h>

#ifdef _MSC_VER
#pragma function(memset, memcpy)
#endif

// Provide the memory operations that the compiler can emit without a CRT.
// Volatile stores keep the optimizer from turning these loops into calls to themselves.
extern "C" void * __cdecl memset(void * dst, int value, size_t count)
{
    auto * bytes = static_cast<volatile uint8_t *>(dst);
    for (size_t i = 0; i < count; ++i)
    {
        bytes[i] = static_cast<uint8_t>(value);
    }
    return dst;
}

extern "C" void * __cdecl memcpy(void * dst, const void * src, size_t count)
{
    auto * out = static_cast<volatile uint8_t *>(dst);
    const auto * in = static_cast<const uint8_t *>(src);
    for (size_t i = 0; i < count; ++i)
    {
        out[i] = in[i];
    }
    return dst;
}
