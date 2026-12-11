#include "tool.hpp"

#include <biyos/biyos.h>

#include <cstddef>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace
{

using bench::check;
using bench::EnvPtr;
using bench::finish;
using bench::message_of;
using bench::ModelPtr;
using bench::Outcome;
using bench::read_model;

constexpr Outcome kSame{.name = "same", .code = 0};
constexpr Outcome kDiffers{.name = "differs", .code = 1};
constexpr Outcome kUnwritable{.name = "unwritable", .code = 3};
constexpr std::string_view kWritten = "written";

void keep_text(const BIYOS_event *event, void *data)
{
    if (std::strcmp(BIYOS_getevtmod(event), "model") == 0)
    {
        *static_cast<std::string *>(data) = BIYOS_getevttext(event);
    }
}

std::optional<std::string> difference(BIYOS_env *env, const BIYOS_model *a, const BIYOS_model *b)
{
    std::string text;
    BIYOS_index hook = 0;
    const BIYOS_int kind = BIYOS_EVTKND_MSG;
    const BIYOS_int level = BIYOS_EVTLVL_INFO;
    check(env, BIYOS_addenvhook(env, keep_text, &text, kind, level, &hook));
    BIYOS_int same = 0;
    const BIYOS_status status = BIYOS_cmpmdl(a, b, &same);
    BIYOS_delenvhook(env, hook);
    check(env, status);
    if (same)
    {
        return std::nullopt;
    }
    return text;
}

BIYOS_int written_as(BIYOS_int format)
{
    return format == BIYOS_FILEFMT_FIXMPS ? BIYOS_FILEFMT_MPS : format;
}

int round_trip(const bench::Arguments &arguments)
{
    const EnvPtr env = bench::new_env();
    bench::Stopwatch watch;
    const ModelPtr model = read_model(env.get(), arguments.source.c_str(), arguments.format);
    watch.lap("read");
    const BIYOS_int format = written_as(arguments.format);
    const std::string scratch = (std::filesystem::path(arguments.scratch) / kWritten).string();
    const BIYOS_status written = BIYOS_writemdl(model.get(), scratch.c_str(), format);
    if (written == BIYOS_ERR_NOTSUP)
    {
        return finish(kUnwritable, watch.times(), message_of(env.get(), written));
    }
    check(env.get(), written);
    watch.lap("write");
    const ModelPtr back = read_model(env.get(), scratch.c_str(), format);
    watch.lap("reread");
    const std::optional<std::string> found = difference(env.get(), model.get(), back.get());
    if (!found)
    {
        return finish(kSame, watch.times());
    }
    return finish(kDiffers, watch.times(), *found);
}

}

int main(int argc, char **argv)
{
    const std::span<char *const> given(argv, static_cast<std::size_t>(argc));
    const std::optional<bench::Arguments> arguments = bench::arguments_of(given.subspan(1));
    if (!arguments || arguments->scratch.empty())
    {
        std::cerr << "usage: roundtrip --scratch <folder> <file> [fixed|nl|cbf]\n";
        return bench::kError.code;
    }
    try
    {
        return round_trip(*arguments);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return bench::kError.code;
    }
}
