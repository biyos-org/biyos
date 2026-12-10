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
};

constexpr std::array kCommands = {
    Entry{.name = "check", .command = check},
    Entry{.name = "convert", .command = convert},
    Entry{.name = "replay", .command = replay},
    Entry{.name = "solve", .command = solve},
    Entry{.name = "version", .command = version},
};

constexpr const char *kUsage =
    "usage: biyos [--json] [--level debug|info|warn|err] [--quiet] [--format NAME] [-o PATH]"
    " (check FILE | convert IN OUT | replay REPRO [name=value ...] |"
    " solve FILE [name=value ...] | version)";

Command command_named(const std::string &name)
{
    if (name.empty())
    {
        throw Usage{.problem = "no command"};
    }
    for (const Entry &entry : kCommands)
    {
        if (entry.name == name)
        {
            return entry.command;
        }
    }
    throw Usage{.problem = "unknown command '" + name + "'"};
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
    const Command command = command_named(args.command);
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
        command(env.get(), args);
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
