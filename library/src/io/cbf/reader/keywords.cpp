#include "io/cbf/reader/keywords.hpp"

#include "io/utils/lines.hpp"
#include "io/utils/report.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace biyos::cbf
{

namespace
{

std::size_t slot_of(Keyword keyword) noexcept
{
    return static_cast<std::size_t>(keyword);
}

}

const Spec *spec_of(std::string_view word) noexcept
{
    for (const Spec &spec : kSpecs)
    {
        if (spec.word == word)
        {
            return &spec;
        }
    }
    return nullptr;
}

void Order::enter(const Lines &lines, const Spec &spec)
{
    const std::string word(spec.word);
    if (!seen(Keyword::Version) && spec.keyword != Keyword::Version)
    {
        bad_file(lines, "the file starts with " + word + ", not VER");
    }
    if (seen(spec.keyword))
    {
        bad_file(lines, word + " appears twice");
    }
    if (spec.group < group_ || (spec.group == group_ && spec.rank > 0 && spec.rank < rank_))
    {
        bad_file(lines, word + " comes after " + std::string(last_));
    }
    if (spec.group > group_ || spec.rank > rank_)
    {
        group_ = spec.group;
        rank_ = spec.rank;
        last_ = spec.word;
    }
    seen_[slot_of(spec.keyword)] = true;
}

bool Order::seen(Keyword keyword) const noexcept
{
    return seen_[slot_of(keyword)];
}

}
