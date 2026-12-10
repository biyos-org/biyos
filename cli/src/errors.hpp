#pragma once

#include <biyos/biyos.h>

#include <string>

namespace biyos::cli
{

struct Usage
{
    std::string problem;
};

struct Failure
{
    BIYOS_status status;
};

inline void ensure(BIYOS_status status)
{
    if (status != BIYOS_OK)
    {
        throw Failure{.status = status};
    }
}

}
