#pragma once

#include "conic.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
#include "io/cbf/writer/writer.hpp"
#include "model/model.hpp"

#include <sstream>
#include <string>
#include <vector>

namespace biyos::test
{

inline std::string cbf_printed(const Model &model)
{
    std::ostringstream output;
    biyos::cbf::Plan(model).print(output);
    return output.str();
}

inline Model cbf_reread(const Model &model)
{
    return read_cbf_sample(cbf_printed(model));
}

inline std::string cbf_refusal(const Model &model)
{
    try
    {
        static_cast<void>(cbf_printed(model));
    }
    catch (const Error &error)
    {
        return error.what();
    }
    return "";
}

inline std::vector<std::string> cbf_reports(const Model &model)
{
    Env env;
    std::vector<std::string> heard;
    const auto record = [&heard](const Event &event) { heard.push_back(event.text); };
    env.events().add_hook(EventKind::Message, EventLevel::Info, record);
    biyos::cbf::Plan(model).report(env.stream(), "t.cbf");
    return heard;
}

}
