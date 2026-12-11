#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/options/options.hpp"
#include "front.hpp"
#include "io/utils/lines.hpp"
#include "linalg/bricks.hpp"
#include "market.hpp"
#include "phases.hpp"
#include "systems.hpp"
#include "utils/integer.hpp"
#include "utils/spec.hpp"

#include <exception>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace
{

using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Option;
using biyos::OptionKind;
using biyos::bench::integer_of;
using biyos::bench::kError;
using biyos::bench::kkt;
using biyos::bench::print;
using biyos::bench::read_market;
using biyos::bench::Record;
using biyos::bench::Shape;
using biyos::bench::Spec;
using biyos::bench::spec_of;
using biyos::bench::System;
using biyos::bench::time_front;
using biyos::bench::time_phases;

constexpr biyos::Index kPlane = 2;
constexpr biyos::Index kSpace = 3;
constexpr std::string_view kScratch = "--scratch";

[[noreturn]] void refuse_value(std::string_view name, std::string_view text)
{
    throw Error(ErrorKind::InvalidArgument,
                "option '" + std::string(name) + "'",
                "cannot take '" + std::string(text) + "'");
}

int int_of(std::string_view name, std::string_view text)
{
    const std::optional<int> value = integer_of<int>(text);
    if (!value)
    {
        refuse_value(name, text);
    }
    return *value;
}

double real_of(std::string_view name, std::string_view text)
{
    const std::optional<double> value = biyos::number_of(text);
    if (!value)
    {
        refuse_value(name, text);
    }
    return *value;
}

void set_option(Env &env, std::string_view argument)
{
    const std::size_t equals = argument.find('=');
    if (equals == std::string_view::npos)
    {
        throw Error(ErrorKind::InvalidArgument, std::string(argument), "is not name=value");
    }
    const std::string_view name = argument.substr(0, equals);
    const std::string_view text = argument.substr(equals + 1);
    const Option option = biyos::find_option(name);
    switch (biyos::kind_of(option))
    {
    case OptionKind::Bool:
        env.options().set_bool(option, int_of(name, text) != 0);
        return;
    case OptionKind::Int:
        env.options().set_int(option, int_of(name, text));
        return;
    case OptionKind::Double:
        env.options().set_double(option, real_of(name, text));
        return;
    case OptionKind::String:
        env.options().set_string(option, text);
        return;
    case OptionKind::Enum:
    case OptionKind::Flags:
        throw Error(ErrorKind::Unsupported,
                    "option '" + std::string(name) + "'",
                    "has no text form here");
    }
}

System read_file(const std::string &path)
{
    std::ifstream input(path);
    if (!input)
    {
        throw Error(ErrorKind::FileAccess, "file '" + path + "'", "cannot be opened");
    }
    return {.matrix = read_market(input, path), .inertia = std::nullopt};
}

Record time_spec(Env &env, const Spec &spec)
{
    switch (spec.shape)
    {
    case Shape::Grid:
        return time_phases(env, kkt(kPlane, spec.first, spec.second));
    case Shape::Cube:
        return time_phases(env, kkt(kSpace, spec.first, spec.second));
    case Shape::Front:
        return time_front(env, spec.first, spec.second);
    }
    throw Error(ErrorKind::Internal, "spec", "has an unknown shape");
}

std::span<char *const> set_next(Env &env, std::span<char *const> options)
{
    if (options.front() != kScratch)
    {
        set_option(env, options.front());
        return options.subspan(1);
    }
    if (options.size() < 2)
    {
        throw Error(ErrorKind::InvalidArgument, std::string(kScratch), "needs a folder");
    }
    return options.subspan(2);
}

Record run(std::span<char *const> arguments)
{
    if (arguments.empty())
    {
        throw Error(ErrorKind::InvalidArgument,
                    "linalg",
                    "takes name=value options, maybe --scratch <folder>, then a source");
    }
    Env env;
    biyos::linalg::add_bricks(env.registry(), env.pool());
    std::span<char *const> options = arguments.first(arguments.size() - 1);
    while (!options.empty())
    {
        options = set_next(env, options);
    }
    const std::string source = arguments.back();
    const std::optional<Spec> spec = spec_of(source);
    if (spec)
    {
        return time_spec(env, *spec);
    }
    return time_phases(env, read_file(source));
}

}

int main(int argc, char **argv)
{
    try
    {
        const Record record =
            run(std::span<char *const>(argv, static_cast<std::size_t>(argc)).subspan(1));
        print(record, std::cout);
        return record.outcome.code;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return kError.code;
    }
}
