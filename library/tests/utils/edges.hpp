#pragma once

#include "core/events/event.hpp"

#include <string>
#include <string_view>

namespace biyos::test
{

inline std::string field_of(const Event &event, std::string_view name)
{
    for (const Field &entry : event.fields)
    {
        if (entry.name == name)
        {
            return entry.value;
        }
    }
    return {};
}

inline bool at_edge(const Event &event,
                    std::string_view module,
                    std::string_view name,
                    std::string_view edge)
{
    return event.module == module && event.text == name && field_of(event, "edge") == edge;
}

}
