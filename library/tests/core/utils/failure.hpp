#pragma once

#include "core/env/error.hpp"

#include <functional>
#include <string>

namespace biyos::test
{

inline std::string failure(const std::function<void()> &body)
{
    try
    {
        body();
    }
    catch (const Error &error)
    {
        return error.what();
    }
    return "no error";
}

}
