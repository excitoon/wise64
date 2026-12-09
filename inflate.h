#pragma once
#include <stdint.h>
#include <stddef.h>
#include <win32_rt.h>

namespace inflate
{

struct BitReader
{
    const uint8_t * src;
    size_t size;
    size_t pos = 0;
    uint32_t bit_buf = 0;
    int bit_cnt = 0;
    bool error = false;

    uint32_t ReadBits(int n)
    {
        while (bit_cnt < n)
        {
            if (pos >= size)
            {
                error = true;
                return 0;
            }
            bit_buf |= static_cast<uint32_t>(src[pos++]) << bit_cnt;
            bit_cnt += 8;
        }
        uint32_t val = bit_buf & ((1u << n) - 1u);
        bit_buf >>= n;
        bit_cnt -= n;
        return val;
    }

    void AlignByte()
    {
        int drop = bit_cnt & 7;
        bit_buf >>= drop;
        bit_cnt -= drop;
    }
};

struct HuffTable
{
    uint16_t count[16]{};
    uint16_t symbol[288]{};
    int max_bits = 0;

    bool Build(const uint8_t * lengths, int num_syms)
    {
        for (int i = 0; i < 16; ++i)
        {
            count[i] = 0;
        }
        max_bits = 0;
        for (int i = 0; i < num_syms; ++i)
        {
            uint8_t len = lengths[i];
            if (len > 15)
            {
                return false;
            }
            if (len > 0)
            {
                count[len]++;
                if (len > max_bits)
                {
                    max_bits = len;
                }
            }
        }
        if (max_bits == 0)
        {
            return true;
        }
        uint16_t offs[16]{};
        uint16_t sum = 0;
        for (int i = 1; i <= 15; ++i)
        {
            offs[i] = sum;
            sum = static_cast<uint16_t>(sum + count[i]);
        }
        for (int i = 0; i < num_syms; ++i)
        {
            if (lengths[i] > 0)
            {
                symbol[offs[lengths[i]]++] = static_cast<uint16_t>(i);
            }
        }
        return true;
    }

    int Decode(BitReader & br) const
    {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= max_bits; ++len)
        {
            code |= static_cast<int>(br.ReadBits(1));
            if (br.error)
            {
                return -1;
            }
            int cnt = count[len];
            if (code - cnt < first)
            {
                return symbol[index + (code - first)];
            }
            index += cnt;
            first += cnt;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
};

inline bool InflateRaw(const uint8_t * src, size_t src_size,
    uint8_t ** out_buf, size_t * out_size, size_t * out_consumed)
{
    static constexpr uint16_t kLenBase[29] =
    {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr uint8_t kLenExtra[29] =
    {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr uint16_t kDistBase[30] =
    {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
        8193, 12289, 16385, 24577
    };
    static constexpr uint8_t kDistExtra[30] =
    {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr uint8_t kClOrder[19] =
    {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    BitReader br{ src, src_size };
    size_t cap = 65536;
    size_t len = 0;
    uint8_t * dst = rt::ZAlloc<uint8_t>(cap);
    if (!dst)
    {
        return false;
    }

    auto EnsureSpace = [&](size_t extra) -> bool
    {
        if (len + extra <= cap)
        {
            return true;
        }
        size_t new_cap = cap * 2;
        while (new_cap < len + extra)
        {
            new_cap *= 2;
        }
        uint8_t * grown = rt::ZAlloc<uint8_t>(new_cap);
        if (!grown)
        {
            return false;
        }
        memcpy(grown, dst, len);
        rt::ZFree(dst);
        dst = grown;
        cap = new_cap;
        return true;
    };

    uint32_t bfinal = 0;
    while (!bfinal)
    {
        bfinal = br.ReadBits(1);
        uint32_t btype = br.ReadBits(2);
        if (br.error)
        {
            rt::ZFree(dst);
            return false;
        }

        if (btype == 0)
        {
            br.AlignByte();
            uint16_t blen = static_cast<uint16_t>(br.ReadBits(16));
            uint16_t nlen = static_cast<uint16_t>(br.ReadBits(16));
            if (br.error || (blen ^ 0xffffu) != nlen || br.pos + blen > br.size || !EnsureSpace(blen))
            {
                rt::ZFree(dst);
                return false;
            }
            memcpy(dst + len, br.src + br.pos, blen);
            len += blen;
            br.pos += blen;
        }
        else if (btype == 1 || btype == 2)
        {
            HuffTable lit_tab{};
            HuffTable dist_tab{};

            if (btype == 1)
            {
                uint8_t lit_lens[288]{};
                for (int i = 0; i <= 143; ++i) lit_lens[i] = 8;
                for (int i = 144; i <= 255; ++i) lit_lens[i] = 9;
                for (int i = 256; i <= 279; ++i) lit_lens[i] = 7;
                for (int i = 280; i <= 287; ++i) lit_lens[i] = 8;
                uint8_t dist_lens[32]{};
                for (int i = 0; i < 32; ++i) dist_lens[i] = 5;
                lit_tab.Build(lit_lens, 288);
                dist_tab.Build(dist_lens, 32);
            }
            else
            {
                int hlit  = static_cast<int>(br.ReadBits(5)) + 257;
                int hdist = static_cast<int>(br.ReadBits(5)) + 1;
                int hclen = static_cast<int>(br.ReadBits(4)) + 4;
                uint8_t cl_lens[19]{};
                for (int i = 0; i < hclen; ++i)
                {
                    cl_lens[kClOrder[i]] = static_cast<uint8_t>(br.ReadBits(3));
                }
                HuffTable cl_tab{};
                if (br.error || !cl_tab.Build(cl_lens, 19))
                {
                    rt::ZFree(dst);
                    return false;
                }
                uint8_t all_lens[320]{};
                int idx = 0;
                while (idx < hlit + hdist)
                {
                    int sym = cl_tab.Decode(br);
                    if (sym < 0)
                    {
                        rt::ZFree(dst);
                        return false;
                    }
                    if (sym < 16)
                    {
                        all_lens[idx++] = static_cast<uint8_t>(sym);
                    }
                    else if (sym == 16)
                    {
                        int rep = static_cast<int>(br.ReadBits(2)) + 3;
                        uint8_t prev = (idx > 0) ? all_lens[idx - 1] : 0;
                        while (rep-- && idx < hlit + hdist) all_lens[idx++] = prev;
                    }
                    else if (sym == 17)
                    {
                        int rep = static_cast<int>(br.ReadBits(3)) + 3;
                        while (rep-- && idx < hlit + hdist) all_lens[idx++] = 0;
                    }
                    else
                    {
                        int rep = static_cast<int>(br.ReadBits(7)) + 11;
                        while (rep-- && idx < hlit + hdist) all_lens[idx++] = 0;
                    }
                }
                if (!lit_tab.Build(all_lens, hlit) || !dist_tab.Build(all_lens + hlit, hdist))
                {
                    rt::ZFree(dst);
                    return false;
                }
            }

            while (true)
            {
                int sym = lit_tab.Decode(br);
                if (sym < 0)
                {
                    rt::ZFree(dst);
                    return false;
                }
                if (sym < 256)
                {
                    if (!EnsureSpace(1))
                    {
                        rt::ZFree(dst);
                        return false;
                    }
                    dst[len++] = static_cast<uint8_t>(sym);
                }
                else if (sym == 256)
                {
                    break;
                }
                else
                {
                    int lidx = sym - 257;
                    if (lidx >= 29)
                    {
                        rt::ZFree(dst);
                        return false;
                    }
                    size_t copy_len = kLenBase[lidx] + br.ReadBits(kLenExtra[lidx]);
                    int dsym = dist_tab.Decode(br);
                    if (dsym < 0 || dsym >= 30 || br.error)
                    {
                        rt::ZFree(dst);
                        return false;
                    }
                    size_t dist = kDistBase[dsym] + br.ReadBits(kDistExtra[dsym]);
                    if (dist == 0 || dist > len || !EnsureSpace(copy_len))
                    {
                        rt::ZFree(dst);
                        return false;
                    }
                    for (size_t k = 0; k < copy_len; ++k)
                    {
                        dst[len] = dst[len - dist];
                        ++len;
                    }
                }
            }
        }
        else
        {
            rt::ZFree(dst);
            return false;
        }
    }

    *out_buf = dst;
    *out_size = len;
    if (out_consumed)
    {
        *out_consumed = br.pos - static_cast<size_t>(br.bit_cnt / 8);
    }
    return true;
}

} // namespace inflate
