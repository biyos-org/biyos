#include "tool.hpp"

#include <biyos/biyos.h>

#include <cstring>
#include <exception>
#include <iostream>
#include <optional>
#include <string>

namespace
{

using bench::check;
using bench::EnvPtr;
using bench::message_of;
using bench::ModelPtr;
using bench::read_model;

constexpr int kSame = 0;
constexpr int kDiffers = 1;
constexpr int kUnwritable = 3;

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

int round_trip(const char *source, const char *scratch, BIYOS_int given)
{
    const EnvPtr env = bench::new_env();
    bench::Stopwatch watch;
    const ModelPtr model = read_model(env.get(), source, given);
    watch.lap("read");
    const BIYOS_int format = written_as(given);
    const BIYOS_status written = BIYOS_writemdl(model.get(), scratch, format);
    if (written == BIYOS_ERR_UNSUPPORTED)
    {
        std::cout << message_of(env.get(), written) << '\n';
        return kUnwritable;
    }
    check(env.get(), written);
    watch.lap("write");
    const ModelPtr back = read_model(env.get(), scratch, format);
    watch.lap("reread");
    const std::optional<std::string> found = difference(env.get(), model.get(), back.get());
    if (!found)
    {
        return kSame;
    }
    std::cout << *found << '\n';
    return kDiffers;
}

std::optional<BIYOS_int> format_of(int argc, char **argv)
{
    if (argc == 3)
    {
        return bench::format_named("");
    }
    if (argc == 4)
    {
        return bench::format_named(argv[3]);
    }
    return std::nullopt;
}

}

int main(int argc, char **argv)
{
    const std::optional<BIYOS_int> format = format_of(argc, argv);
    if (!format)
    {
        std::cerr << "usage: roundtrip <file> <scratch> [fixed|nl|cbf]\n";
        return bench::kError;
    }
    try
    {
        return round_trip(argv[1], argv[2], *format);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return bench::kError;
    }
}
