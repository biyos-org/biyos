#pragma once

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "tree/domain.hpp"

#include <span>
#include <string>

namespace biyos::test
{

inline std::string picture(std::span<const Real> values)
{
    std::string text;
    for (const Real value : values)
    {
        text += " " + text_of(value);
    }
    return text;
}

inline std::string picture(const tree::Box &box)
{
    return "lower" + picture(box.lower()) + "\nupper" + picture(box.upper()) + "\n";
}

}
