#include "arguments.hpp"

#include "errors.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace biyos::cli
{

namespace
{

struct Level
{
    std::string_view name;
    BIYOS_int value;
};

constexpr std::array kLevels = {
    Level{.name = "debug", .value = BIYOS_EVTLVL_DBG},
    Level{.name = "info", .value = BIYOS_EVTLVL_INFO},
    Level{.name = "warn", .value = BIYOS_EVTLVL_WARN},
    Level{.name = "err", .value = BIYOS_EVTLVL_ERR},
};

BIYOS_int level_named(std::string_view name)
{
    for (const Level &level : kLevels)
    {
        if (level.name == name)
        {
            return level.value;
        }
    }
    throw Usage{.problem = "unknown level '" + std::string(name) + "'"};
}

std::string value_after(std::span<char *const> words, std::size_t &at)
{
    const std::string flag = words[at];
    if (++at == words.size())
    {
        throw Usage{.problem = flag + " needs a value"};
    }
    return words[at];
}

bool is_flag(std::string_view word)
{
    return word.size() > 1 && word.front() == '-';
}

void add_word(Arguments &args, std::string_view word)
{
    if (is_flag(word))
    {
        throw Usage{.problem = "unknown flag " + std::string(word)};
    }
    if (args.command.empty())
    {
        args.command = word;
    }
    else
    {
        args.operands.emplace_back(word);
    }
}

void enter_ampl(Arguments &args)
{
    if (!args.command.empty())
    {
        args.operands.insert(args.operands.begin(), args.command);
    }
    args.command = kAmpl;
}

}

Arguments parse(std::span<char *const> words)
{
    Arguments args;
    bool ampl = false;
    for (std::size_t at = 0; at < words.size(); ++at)
    {
        const std::string_view word = words[at];
        if (word == "--json")
        {
            args.json = true;
        }
        else if (word == "--quiet")
        {
            args.level = BIYOS_EVTLVL_ERR;
        }
        else if (word == "--level")
        {
            args.level = level_named(value_after(words, at));
        }
        else if (word == "--format")
        {
            args.format = value_after(words, at);
        }
        else if (word == "-o")
        {
            args.output = value_after(words, at);
        }
        else if (word == kAmpl)
        {
            ampl = true;
        }
        else
        {
            add_word(args, word);
        }
    }
    if (ampl)
    {
        enter_ampl(args);
    }
    return args;
}

}
