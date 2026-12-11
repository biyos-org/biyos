#include "commands/commands.hpp"
#include "errors.hpp"
#include "handles.hpp"
#include "models.hpp"
#include "options.hpp"
#include "solving/sol.hpp"
#include "solving/solve.hpp"

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::cli
{

namespace
{

constexpr const char *kOptionsVariable = "biyos_options";
constexpr std::string_view kSpaces = " \t\n\r";
constexpr std::string_view kNl = ".nl";
constexpr std::string_view kSol = ".sol";

std::size_t word_end(std::string_view text, std::size_t at)
{
    bool quoted = false;
    for (; at < text.size(); ++at)
    {
        if (text[at] == '"')
        {
            quoted = !quoted;
        }
        else if (!quoted && kSpaces.find(text[at]) != std::string_view::npos)
        {
            break;
        }
    }
    return at;
}

std::vector<std::string> words_of(std::string_view text)
{
    std::vector<std::string> words;
    std::size_t at = text.find_first_not_of(kSpaces);
    while (at != std::string_view::npos)
    {
        const std::size_t end = word_end(text, at);
        words.emplace_back(text.substr(at, end - at));
        at = text.find_first_not_of(kSpaces, end);
    }
    return words;
}

std::string stub_of(const std::string &word)
{
    return word.ends_with(kNl) ? word.substr(0, word.size() - kNl.size()) : word;
}

std::string unquoted(const std::string &word)
{
    const std::size_t start = word.find('=');
    if (start == std::string::npos)
    {
        return word;
    }
    const std::string_view value = std::string_view(word).substr(start + 1);
    if (value.size() < 2 || value.front() != '"' || value.back() != '"')
    {
        return word;
    }
    return word.substr(0, start + 1) + std::string(value.substr(1, value.size() - 2));
}

std::vector<std::string> option_words(std::span<const std::string> line)
{
    const char *text = std::getenv(kOptionsVariable);
    std::vector<std::string> words = text == nullptr ? std::vector<std::string>{} : words_of(text);
    words.insert(words.end(), line.begin(), line.end());
    for (std::string &word : words)
    {
        word = unquoted(word);
    }
    return words;
}

}

void ampl(BIYOS_env *env, const Arguments &args)
{
    if (args.operands.empty())
    {
        throw Usage{.problem = "-AMPL takes STUB then name=value options"};
    }
    const std::string stub = stub_of(args.operands[0]);
    const std::string sol = stub + std::string(kSol);
    std::filesystem::remove(sol);
    const std::vector<Setting> settings =
        settings_of(env, option_words(std::span(args.operands).subspan(1)));
    set_options(env, settings);
    const Model mdl = read_model(env, stub + std::string(kNl), BIYOS_FILEFMT_NL);
    set_options(mdl.get(), settings);
    const Result res = solved(env, mdl.get());
    write_sol(mdl.get(), res.get(), sol);
}

}
