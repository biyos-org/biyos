#include "arguments.hpp"

#include "errors.hpp"

#include <string_view>

namespace biyos::cli
{

namespace
{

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

}

Arguments parse(std::span<char *const> words)
{
    Arguments args;
    for (const std::string_view word : words)
    {
        add_word(args, word);
    }
    return args;
}

}
