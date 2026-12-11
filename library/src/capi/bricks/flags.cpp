#include "capi/bricks/flags.hpp"

#include "biyos/biyos.h"

namespace biyos::capi
{

Capabilities capabilities_of(BIYOS_mask flags) noexcept
{
    Capabilities capabilities{};
    for (const Flag &flag : kFlags)
    {
        capabilities.*flag.claim = (flags & flag.bit) != 0;
    }
    return capabilities;
}

BIYOS_mask flags_of(const Capabilities &capabilities) noexcept
{
    BIYOS_mask flags = 0;
    for (const Flag &flag : kFlags)
    {
        if (capabilities.*flag.claim)
        {
            flags |= flag.bit;
        }
    }
    return flags;
}

}
