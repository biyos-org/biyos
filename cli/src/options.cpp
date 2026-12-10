#include "options.hpp"

#include "errors.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <system_error>

namespace biyos::cli
{

namespace
{

using Parsed = std::optional<Value>;

Parsed truth_of(BIYOS_env *, BIYOS_int, std::string_view text)
{
    if (text == "true" || text == "1")
    {
        return true;
    }
    if (text == "false" || text == "0")
    {
        return false;
    }
    return std::nullopt;
}

Parsed integer_of(BIYOS_env *, BIYOS_int, std::string_view text)
{
    BIYOS_int value = 0;
    const char *end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end)
    {
        return std::nullopt;
    }
    return value;
}

Parsed real_of(BIYOS_env *, BIYOS_int, std::string_view text)
{
    constexpr std::string_view kStarts = "-.0123456789iInN";
    if (text.empty() || kStarts.find(text.front()) == std::string_view::npos ||
        text.find_first_of("xX") != std::string_view::npos)
    {
        return std::nullopt;
    }
    BIYOS_real value = 0.0;
#if defined(__cpp_lib_to_chars)
    const char *end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    const bool whole = result.ec == std::errc{} && result.ptr == end;
#else
    const std::string copy(text);
    char *end = nullptr;
    errno = 0;
    value = std::strtod(copy.c_str(), &end);
    const bool whole = end == copy.c_str() + copy.size() && errno != ERANGE;
#endif
    if (!whole)
    {
        return std::nullopt;
    }
    return value;
}

Parsed text_of(BIYOS_env *, BIYOS_int, std::string_view text)
{
    return std::string(text);
}

Parsed choice_of(BIYOS_env *env, BIYOS_int option, std::string_view text)
{
    BIYOS_index n = 0;
    ensure(BIYOS_getnoptval(env, option, &n));
    std::vector<BIYOS_int> numbers(static_cast<std::size_t>(n));
    std::vector<const char *> names(static_cast<std::size_t>(n));
    ensure(BIYOS_getoptval(env, option, n, numbers.data(), names.data()));
    for (std::size_t at = 0; at < names.size(); ++at)
    {
        if (std::string_view(names[at]) == text)
        {
            return numbers[at];
        }
    }
    return std::nullopt;
}

struct Parser
{
    BIYOS_int kind;
    Parsed (*parse)(BIYOS_env *env, BIYOS_int option, std::string_view text);
};

constexpr std::array kParsers = {
    Parser{.kind = BIYOS_OPTKND_BOOL, .parse = truth_of},
    Parser{.kind = BIYOS_OPTKND_INT, .parse = integer_of},
    Parser{.kind = BIYOS_OPTKND_DBL, .parse = real_of},
    Parser{.kind = BIYOS_OPTKND_STR, .parse = text_of},
    Parser{.kind = BIYOS_OPTKND_ENUM, .parse = choice_of},
};

std::optional<BIYOS_int> option_named(BIYOS_env *env, std::string_view name)
{
    BIYOS_int n = 0;
    ensure(BIYOS_getnopt(env, &n));
    for (BIYOS_int option = 1; option <= n; ++option)
    {
        const char *known = nullptr;
        ensure(BIYOS_getoptname(env, option, &known));
        if (std::string_view(known) == name)
        {
            return option;
        }
    }
    return std::nullopt;
}

const Parser &parser_of(BIYOS_env *env, BIYOS_int option, std::string_view name)
{
    BIYOS_int kind = 0;
    ensure(BIYOS_getoptknd(env, option, &kind));
    for (const Parser &parser : kParsers)
    {
        if (parser.kind == kind)
        {
            return parser;
        }
    }
    throw Usage{.problem = "the program cannot set option '" + std::string(name) + "'"};
}

Setting setting_of(BIYOS_env *env, const std::string &word)
{
    const std::size_t sign = word.find('=');
    if (sign == std::string::npos)
    {
        throw Usage{.problem = "expected name=value, got '" + word + "'"};
    }
    const std::string_view name = std::string_view(word).substr(0, sign);
    const std::string_view text = std::string_view(word).substr(sign + 1);
    const std::optional<BIYOS_int> option = option_named(env, name);
    if (!option)
    {
        throw Usage{.problem = "unknown option in '" + word + "'"};
    }
    const Parsed value = parser_of(env, *option, name).parse(env, *option, text);
    if (!value)
    {
        throw Usage{.problem = "bad value in '" + word + "'"};
    }
    BIYOS_int scope = 0;
    ensure(BIYOS_getoptscope(env, *option, &scope));
    return Setting{.option = *option, .scope = scope, .value = *value};
}

template <typename Target> struct Setters
{
    BIYOS_status (*truth)(Target *target, BIYOS_int opt, BIYOS_int val);
    BIYOS_status (*integer)(Target *target, BIYOS_int opt, BIYOS_int val);
    BIYOS_status (*real)(Target *target, BIYOS_int opt, BIYOS_real val);
    BIYOS_status (*text)(Target *target, BIYOS_int opt, const char *val);
};

constexpr Setters<BIYOS_env> kEnvSetters{
    .truth = BIYOS_setenvboolopt,
    .integer = BIYOS_setenvintopt,
    .real = BIYOS_setenvdblopt,
    .text = BIYOS_setenvstropt,
};

constexpr Setters<BIYOS_model> kModelSetters{
    .truth = BIYOS_setmdlboolopt,
    .integer = BIYOS_setmdlintopt,
    .real = BIYOS_setmdldblopt,
    .text = BIYOS_setmdlstropt,
};

template <typename Target> struct Assign
{
    Target *target;
    const Setters<Target> &setters;
    BIYOS_int option;

    BIYOS_status operator()(bool value) const
    {
        return setters.truth(target, option, value ? 1 : 0);
    }

    BIYOS_status operator()(BIYOS_int value) const
    {
        return setters.integer(target, option, value);
    }

    BIYOS_status operator()(BIYOS_real value) const { return setters.real(target, option, value); }

    BIYOS_status operator()(const std::string &value) const
    {
        return setters.text(target, option, value.c_str());
    }
};

template <typename Target>
void set_scope(Target *target,
               const Setters<Target> &setters,
               BIYOS_int scope,
               std::span<const Setting> settings)
{
    for (const Setting &setting : settings)
    {
        if (setting.scope == scope)
        {
            const Assign<Target> assign{.target = target,
                                        .setters = setters,
                                        .option = setting.option};
            ensure(std::visit(assign, setting.value));
        }
    }
}

}

std::vector<Setting> settings_of(BIYOS_env *env, std::span<const std::string> words)
{
    std::vector<Setting> settings;
    for (const std::string &word : words)
    {
        settings.push_back(setting_of(env, word));
    }
    return settings;
}

void set_options(BIYOS_env *env, std::span<const Setting> settings)
{
    set_scope(env, kEnvSetters, BIYOS_OPTSCOPE_ENV, settings);
}

void set_options(BIYOS_model *mdl, std::span<const Setting> settings)
{
    set_scope(mdl, kModelSetters, BIYOS_OPTSCOPE_MDL, settings);
}

}
