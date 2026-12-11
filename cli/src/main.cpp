#include "arguments.hpp"
#include "commands/commands.hpp"
#include "errors.hpp"
#include "events.hpp"
#include "handles.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <span>
#include <string>
#include <string_view>

namespace biyos::cli
{

namespace
{

using Command = void (*)(BIYOS_env *env, const Arguments &args);

struct Entry
{
    std::string_view name;
    Command command;
    bool takes_format;
    bool takes_output;
};

constexpr std::array kCommands = {
    Entry{.name = kAmpl, .command = ampl, .takes_format = false, .takes_output = false},
    Entry{.name = "check", .command = check, .takes_format = true, .takes_output = false},
    Entry{.name = "convert", .command = convert, .takes_format = true, .takes_output = false},
    Entry{.name = "replay", .command = replay, .takes_format = false, .takes_output = true},
    Entry{.name = "solve", .command = solve, .takes_format = true, .takes_output = true},
    Entry{.name = "version", .command = version, .takes_format = false, .takes_output = false},
};

constexpr const char *kUsage =
    "usage: biyos [--json] [--level debug|info|warn|err] [--quiet] [--format NAME] [-o PATH]"
    " (check FILE | convert IN OUT | replay REPRO [name=value ...] |"
    " solve FILE [name=value ...] | version | STUB -AMPL [name=value ...])";

const Entry &entry_named(const std::string &name)
{
    if (name.empty())
    {
        throw Usage{.problem = "no command"};
    }
    for (const Entry &entry : kCommands)
    {
        if (entry.name == name)
        {
            return entry;
        }
    }
    throw Usage{.problem = "unknown command '" + name + "'"};
}

void refuse_unused(const Entry &entry, const Arguments &args)
{
    const std::string name(entry.name);
    if (!args.format.empty() && !entry.takes_format)
    {
        throw Usage{.problem = name + " takes no --format"};
    }
    if (!args.output.empty() && !entry.takes_output)
    {
        throw Usage{.problem = name + " takes no -o"};
    }
}

void complain(std::string_view text)
{
    std::fprintf(stderr, "biyos: %.*s\n", static_cast<int>(text.size()), text.data());
}

int report(BIYOS_env *env, BIYOS_status status, const Printer &printer)
{
    if (printer.error_shown)
    {
        return 1;
    }
    BIYOS_error err{};
    err.size = sizeof err;
    if (BIYOS_lasterror(env, &err) == BIYOS_OK && err.msg[0] != '\0')
    {
        complain(err.msg);
    }
    else
    {
        complain("error " + std::to_string(status));
    }
    return 1;
}

int run(const Arguments &args)
{
    const Entry &entry = entry_named(args.command);
    refuse_unused(entry, args);
    Printer printer = printer_for(args.json);
    BIYOS_env *raw_env = nullptr;
    if (BIYOS_newenv(&raw_env) != BIYOS_OK)
    {
        complain("cannot create an environment");
        return 1;
    }
    const Env env(raw_env);
    try
    {
        listen(env.get(), printer, args.level);
        entry.command(env.get(), args);
    }
    catch (const Failure &failure)
    {
        return report(env.get(), failure.status, printer);
    }
    return 0;
}

std::span<char *const> words_of(int argc, char **argv)
{
    const std::span<char *const> all(argv, static_cast<std::size_t>(argc));
    return all.empty() ? all : all.subspan(1);
}

int start(int argc, char **argv)
{
    try
    {
        return run(parse(words_of(argc, argv)));
    }
    catch (const Usage &usage)
    {
        complain(usage.problem);
        std::fprintf(stderr, "%s\n", kUsage);
        return 2;
    }
    catch (const std::exception &error)
    {
        complain(error.what());
        return 1;
    }
}

}

}

int main(int argc, char **argv)
{
    return biyos::cli::start(argc, argv);
}
