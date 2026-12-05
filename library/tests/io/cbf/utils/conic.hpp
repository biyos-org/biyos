#pragma once

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "io/cbf/cbf.hpp"
#include "model/model.hpp"
#include "sample.hpp"

#include <initializer_list>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::test
{

inline constexpr Real kFree = std::numeric_limits<Real>::infinity();

inline Parts blank()
{
    Parts parts;
    parts.quadratic.starts = {0};
    parts.special_ordered_sets.starts = {0};
    parts.cones.starts = {0};
    parts.cones.parameter_starts = {0};
    return parts;
}

inline Variable free_variable(VariableKind kind = VariableKind::Continuous)
{
    return Variable{.kind = kind, .lower = -kFree, .upper = kFree};
}

inline Variable nonnegative(VariableKind kind = VariableKind::Continuous)
{
    return Variable{.kind = kind, .lower = 0.0, .upper = kFree};
}

inline Objective goal(Index function, ObjectiveSense sense)
{
    Objective objective = default_objective(function, 0);
    objective.sense = sense;
    return objective;
}

inline std::string lines_of(std::initializer_list<std::string_view> lines)
{
    std::string joined;
    for (const std::string_view line : lines)
    {
        joined.append(line).append("\n");
    }
    return joined;
}

inline std::string cbf_line(int line, std::string_view message)
{
    return "bad file: file 't.cbf' line " + std::to_string(line) + ": " + std::string(message);
}

inline Model read_cbf_text(Env &env, std::string_view text)
{
    std::istringstream input{std::string(text)};
    return read_cbf(env.stream(), input, "t.cbf");
}

inline Model read_cbf_sample(std::string_view text)
{
    Env env;
    return read_cbf_text(env, text);
}

inline std::string cbf_fault(std::string_view text)
{
    Env env;
    try
    {
        read_cbf_text(env, text);
    }
    catch (const Error &error)
    {
        return error.what();
    }
    return "";
}

inline std::vector<std::string> heard_in(std::string_view text, EventLevel level)
{
    Env env;
    std::vector<std::string> heard;
    const auto record = [&heard](const Event &event) { heard.push_back(event.text); };
    env.events().add_hook(EventKind::Message, level, record);
    read_cbf_text(env, text);
    return heard;
}

}
