#pragma once

#include "core/events/event.hpp"

#include <string_view>

namespace biyos::test
{

inline bool at_edge(const Event &event,
                    std::string_view module,
                    std::string_view name,
                    std::string_view edge)
{
    if (event.module != module || event.text != name)
    {
        return false;
    }
    for (const Field &entry : event.fields)
    {
        if (entry.name == "edge")
        {
            return entry.value == edge;
        }
    }
    return false;
}

}
