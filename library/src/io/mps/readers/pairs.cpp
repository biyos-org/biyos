#include "io/mps/readers/pairs.hpp"

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/identical.hpp"
#include "core/text/text.hpp"
#include "io/draft/draft.hpp"
#include "io/utils/lines.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"

#include <algorithm>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace biyos
{

namespace
{

std::pair<Index, Index> place_of(const PairLine &read) noexcept
{
    return {read.pair.column, read.pair.row};
}

std::string name_of(const Draft &draft, const DraftEntry &pair)
{
    const std::span<const std::string_view> names = draft.column_names.names();
    const std::string column = quote(names[to_size(pair.column)]);
    return "pair (" + column + ", " + quote(names[to_size(pair.row)]) + ")";
}

}

void Pairs::read(const Lines &lines, const Draft &draft)
{
    const Fields fields = uncommented(lines.fields(), 1);
    if (fields.size() != 3)
    {
        bad_file(lines, "a quadratic line holds two columns and a value");
    }
    const Index column = find_in(draft.column_names, lines, "column", fields[0]);
    const Index row = find_in(draft.column_names, lines, "column", fields[1]);
    const Real value = value_of(lines, fields[2]);
    if (row == column && !halvable(value))
    {
        bad_file(lines, "half of " + quote(fields[2]) + " is not a double");
    }
    const DraftEntry pair{.row = row, .column = column, .value = value};
    read_.push_back(PairLine{.pair = pair, .number = lines.number()});
}

void Pairs::close_triangle(const Lines &lines, Draft &draft)
{
    sort(lines, draft);
    for (const PairLine &read : read_)
    {
        if (read.pair.row < read.pair.column)
        {
            const std::string name = name_of(draft, read.pair);
            bad_file(lines.where(read.number), name + " lies above the diagonal");
        }
        draft.pairs.push_back(read.pair);
    }
}

void Pairs::close_matrix(const Lines &lines, Draft &draft)
{
    sort(lines, draft);
    for (const PairLine &read : read_)
    {
        check_mirror(lines, draft, read);
        if (read.pair.row >= read.pair.column)
        {
            draft.pairs.push_back(read.pair);
        }
    }
}

void Pairs::sort(const Lines &lines, const Draft &draft)
{
    std::ranges::stable_sort(read_, {}, place_of);
    const auto repeat = std::ranges::adjacent_find(read_, {}, place_of);
    if (repeat != read_.end())
    {
        const std::string name = name_of(draft, repeat->pair);
        bad_file(lines.where(std::next(repeat)->number), name + " is repeated");
    }
}

void Pairs::check_mirror(const Lines &lines, const Draft &draft, const PairLine &read) const
{
    const std::pair mirrored(read.pair.row, read.pair.column);
    const auto mirror = std::ranges::lower_bound(read_, mirrored, {}, place_of);
    if (mirror == read_.end() || place_of(*mirror) != mirrored)
    {
        bad_file(lines.where(read.number), name_of(draft, read.pair) + " has no mirror");
    }
    if (!identical(mirror->pair.value, read.pair.value))
    {
        const std::string place = " differs from its mirror on line " + text_of(mirror->number);
        bad_file(lines.where(read.number), name_of(draft, read.pair) + place);
    }
}

}
