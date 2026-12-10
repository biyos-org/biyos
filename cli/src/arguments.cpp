#include "arguments.hpp"

#include "errors.hpp"

#include <cstddef>
#include <string_view>

namespace biyos::cli
{

namespace
{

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

}

Arguments parse(std::span<char *const> words)
{
    Arguments args;
    for (std::size_t at = 0; at < words.size(); ++at)
    {
        const std::string_view word = words[at];
        if (word == "--format")
        {
            args.format = value_after(words, at);
        }
        else
        {
            add_word(args, word);
        }
    }
    return args;
}

}
