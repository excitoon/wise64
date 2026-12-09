#include <ne_parser.h>
#include <win32_rt.h>

namespace
{
constexpr uint16_t Rd16(const uint8_t * p)
{
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

constexpr uint32_t Rd32(const uint8_t * p)
{
    return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

size_t ParseNeEndAndName(const uint8_t * data, size_t size, size_t lfanew,
    char * mod_name, size_t mod_cap)
{
    if (size - lfanew < 0x40)
    {
        return 0;
    }

    const uint16_t seg_count       = Rd16(data + lfanew + 0x1c);
    const uint16_t nonres_name_len = Rd16(data + lfanew + 0x20);
    const uint16_t seg_table_rel   = Rd16(data + lfanew + 0x22);
    const uint16_t res_table_rel   = Rd16(data + lfanew + 0x24);
    const uint16_t res_name_rel    = Rd16(data + lfanew + 0x26);
    const uint32_t nonres_name_off = Rd32(data + lfanew + 0x2c);
    uint16_t align_shift           = Rd16(data + lfanew + 0x32);
    if (align_shift == 0)
    {
        align_shift = 9;
    }

    const size_t rname_off = lfanew + res_name_rel;
    if (rname_off < size)
    {
        const uint8_t len = data[rname_off];
        if (len > 0 && rname_off + 1 + len <= size && mod_cap > 0)
        {
            const size_t n = (len < mod_cap - 1) ? len : (mod_cap - 1);
            memcpy(mod_name, data + rname_off + 1, n);
            mod_name[n] = '\0';
        }
    }

    size_t max_end = 0;

    const size_t seg_off = lfanew + seg_table_rel;
    for (uint16_t i = 0; i < seg_count; ++i)
    {
        const size_t e = seg_off + static_cast<size_t>(i) * 8;
        if (e + 8 > size)
        {
            break;
        }
        const uint16_t sector = Rd16(data + e);
        const uint16_t length = Rd16(data + e + 2);
        if (sector > 0)
        {
            const size_t real_len = (length == 0) ? 65536u : static_cast<size_t>(length);
            const size_t end = (static_cast<size_t>(sector) << align_shift) + real_len;
            if (end > max_end)
            {
                max_end = end;
            }
        }
    }

    const size_t rsrc_off = lfanew + res_table_rel;
    if (rsrc_off + 2 <= size && res_table_rel != res_name_rel)
    {
        const uint16_t rsrc_shift = Rd16(data + rsrc_off);
        size_t p = rsrc_off + 2;
        while (p + 2 <= size)
        {
            const uint16_t type_id = Rd16(data + p);
            if (type_id == 0 || p + 8 > size)
            {
                break;
            }
            const uint16_t count = Rd16(data + p + 2);
            p += 8;
            for (uint16_t r = 0; r < count; ++r)
            {
                if (p + 12 > size)
                {
                    break;
                }
                const uint16_t offset = Rd16(data + p);
                const uint16_t length = Rd16(data + p + 2);
                const size_t end = (static_cast<size_t>(offset) + length) << rsrc_shift;
                if (end > max_end)
                {
                    max_end = end;
                }
                p += 12;
            }
        }
    }

    if (nonres_name_off > 0 && nonres_name_len > 0)
    {
        const size_t end = static_cast<size_t>(nonres_name_off) + nonres_name_len;
        if (end > max_end)
        {
            max_end = end;
        }
    }

    return max_end;
}
} // namespace

bool InspectExeImage(const uint8_t * data, size_t size, ExeImageInfo & out)
{
    out = ExeImageInfo{};
    if (!data || size < 0x40 || data[0] != 'M' || data[1] != 'Z')
    {
        return false;
    }

    out.exe_type = 0x5a4d;
    const uint32_t lfanew = Rd32(data + 0x3c);
    if (lfanew > 0 && lfanew <= size - 4)
    {
        const uint16_t sig = Rd16(data + lfanew);
        if (sig == 0x454e)
        {
            out.exe_type = 0x454e;
            out.image_end_offset = ParseNeEndAndName(
                data, size, lfanew, out.ne_module_name, sizeof(out.ne_module_name));
        }
        else if (sig == 0x454c || sig == 0x584c)
        {
            out.exe_type = sig;
        }
        else if (Rd32(data + lfanew) == 0x00004550)
        {
            out.exe_type = 0x4550;
        }
    }
    return true;
}
