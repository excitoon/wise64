#pragma once
#include <stdint.h>
#include <stddef.h>

struct ExeImageInfo
{
    uint16_t exe_type = 0;
    size_t   image_end_offset = 0;
    char     ne_module_name[256]{};
};

bool InspectExeImage(const uint8_t * data, size_t size, ExeImageInfo & out);
