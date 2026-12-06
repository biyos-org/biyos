#pragma once

#include "capi/utils/entry.hpp"

#include <cstddef>
#include <string_view>

namespace biyos::capi
{

inline void write_text(std::string_view text, std::size_t cap, char *buf, std::size_t *len)
{
    require(len, "len");
    if (cap > 0)
    {
        const std::size_t written = text.copy(require(buf, "buf"), cap - 1);
        buf[written] = '\0';
    }
    *len = text.size();
}

}
