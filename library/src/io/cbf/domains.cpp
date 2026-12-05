#include "io/cbf/domains.hpp"

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "model/model.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>

namespace biyos::cbf
{

namespace
{

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

struct LinearWord
{
    std::string_view word;
    Linear linear;
    Real lower;
    Real upper;
};

struct ConicWord
{
    std::string_view word;
    ConeKind kind;
};

constexpr std::array kLinearWords{
    LinearWord{.word = "F", .linear = Linear::Free, .lower = -kInfinity, .upper = kInfinity},
    LinearWord{.word = "L+", .linear = Linear::Nonnegative, .lower = 0.0, .upper = kInfinity},
    LinearWord{.word = "L-", .linear = Linear::Nonpositive, .lower = -kInfinity, .upper = 0.0},
    LinearWord{.word = "L=", .linear = Linear::Zero, .lower = 0.0, .upper = 0.0},
};

constexpr std::array kConicWords{
    ConicWord{.word = "Q", .kind = ConeKind::SecondOrder},
    ConicWord{.word = "QR", .kind = ConeKind::Rotated},
    ConicWord{.word = "EXP", .kind = ConeKind::Exponential},
    ConicWord{.word = "EXP*", .kind = ConeKind::DualExponential},
};

constexpr std::array kTableWords{
    ConicWord{.word = "POW", .kind = ConeKind::Power},
    ConicWord{.word = "POW*", .kind = ConeKind::DualPower},
};

const LinearWord &entry_of(Linear linear) noexcept
{
    for (const LinearWord &entry : kLinearWords)
    {
        if (entry.linear == linear)
        {
            return entry;
        }
    }
    return kLinearWords.front();
}

template <std::size_t N>
std::optional<ConeKind> kind_in(const std::array<ConicWord, N> &words, std::string_view word)
{
    for (const ConicWord &entry : words)
    {
        if (entry.word == word)
        {
            return entry.kind;
        }
    }
    return std::nullopt;
}

template <std::size_t N>
std::string_view word_in(const std::array<ConicWord, N> &words, ConeKind kind)
{
    for (const ConicWord &entry : words)
    {
        if (entry.kind == kind)
        {
            return entry.word;
        }
    }
    return {};
}

std::optional<Index> table_of(std::string_view digits)
{
    Index table = 0;
    const char *last = digits.data() + digits.size();
    const std::from_chars_result result = std::from_chars(digits.data(), last, table);
    if (digits.empty() || result.ec != std::errc() || result.ptr != last || table < 0)
    {
        return std::nullopt;
    }
    return table;
}

std::optional<Domain> parametric_of(std::string_view word)
{
    const std::size_t colon = word.find(':');
    if (colon == std::string_view::npos)
    {
        return std::nullopt;
    }
    const std::optional<Index> table = table_of(word.substr(1, colon - 1));
    const std::optional<ConeKind> kind = kind_in(kTableWords, word.substr(colon + 1));
    if (!table || !kind)
    {
        return std::nullopt;
    }
    return Conic{.kind = *kind, .table = *table};
}

}

std::optional<Domain> domain_of(std::string_view word)
{
    for (const LinearWord &entry : kLinearWords)
    {
        if (entry.word == word)
        {
            return entry.linear;
        }
    }
    if (const std::optional<ConeKind> kind = kind_in(kConicWords, word))
    {
        return Conic{.kind = *kind, .table = kNoTable};
    }
    if (word.starts_with('@'))
    {
        return parametric_of(word);
    }
    return std::nullopt;
}

std::string word_of(const Domain &domain)
{
    if (const Linear *linear = std::get_if<Linear>(&domain))
    {
        return std::string(entry_of(*linear).word);
    }
    const Conic &conic = std::get<Conic>(domain);
    if (conic.table == kNoTable)
    {
        return std::string(word_in(kConicWords, conic.kind));
    }
    return "@" + text_of(conic.table) + ":" + std::string(word_in(kTableWords, conic.kind));
}

Real lower_of(Linear linear) noexcept
{
    return entry_of(linear).lower;
}

Real upper_of(Linear linear) noexcept
{
    return entry_of(linear).upper;
}

}
