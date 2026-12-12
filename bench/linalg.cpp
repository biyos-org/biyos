#include "linalg/factor.hpp"
#include "linalg/market.hpp"
#include "linalg/options.hpp"
#include "linalg/record.hpp"
#include "linalg/spec.hpp"
#include "linalg/systems.hpp"
#include "tool.hpp"

#include <biyos/biyos.h>

#include <cstddef>
#include <exception>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{

using bench::EnvPtr;
using bench::kScratch;
using bench::Spec;
using bench::System;

System read_file(const std::string &path)
{
    std::ifstream input(path);
    if (!input)
    {
        throw std::runtime_error("file '" + path + "': cannot be opened");
    }
    return {.matrix = bench::read_market(input, path), .inertia = std::nullopt};
}

System system_of(const std::string &source)
{
    const std::optional<Spec> spec = bench::spec_of(source);
    if (spec)
    {
        return bench::kkt(spec->dimensions, spec->side, spec->rows);
    }
    return read_file(source);
}

std::span<char *const> set_next(BIYOS_env *env, std::span<char *const> options)
{
    if (options.front() != kScratch)
    {
        bench::set_option(env, options.front());
        return options.subspan(1);
    }
    if (options.size() < 2)
    {
        throw std::runtime_error(std::string(kScratch) + ": needs a folder");
    }
    return options.subspan(2);
}

int run(std::span<char *const> given)
{
    const EnvPtr env = bench::new_env();
    std::span<char *const> options = given.first(given.size() - 1);
    while (!options.empty())
    {
        options = set_next(env.get(), options);
    }
    const System system = system_of(given.back());
    return bench::report(system, bench::factored(env.get(), system.matrix));
}

}

int main(int argc, char **argv)
{
    const std::span<char *const> given =
        std::span<char *const>(argv, static_cast<std::size_t>(argc)).subspan(1);
    if (given.empty())
    {
        std::cerr
            << "usage: linalg [name=value ...] [--scratch <folder>] <file|grid:n:m|cube:n:m>\n";
        return bench::kError.code;
    }
    try
    {
        return run(given);
    }
    catch (const std::exception &error)
    {
        return bench::finish(bench::kError, {}, error.what());
    }
}
