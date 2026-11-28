#pragma once

#include "core/env/error.hpp"
#include "core/text/text.hpp"

#include <string>
#include <string_view>

namespace biyos::capi
{

inline void check_return(int value, std::string_view brick, std::string_view function)
{
    if (value != 0)
    {
        const std::string reason = std::string(function) + " returned " + text_of(value);
        throw Error(ErrorKind::Brick, std::string(brick), reason);
    }
}

}
