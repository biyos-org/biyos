#pragma once

#include "core/env/error.hpp"

#include <string>
#include <string_view>

namespace biyos::ipm
{

inline void check_prepared(bool prepared, std::string_view brick, std::string_view operation)
{
    if (!prepared)
    {
        throw Error(ErrorKind::Internal,
                    std::string(brick),
                    std::string(operation) + " before prepare");
    }
}

}
