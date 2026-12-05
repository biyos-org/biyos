#include "market.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "io/utils/lines.hpp"
#include "linalg/sparse/matrix.hpp"
#include "utils/entries.hpp"
#include "utils/integer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <istream>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::bench
{

namespace
{

constexpr std::array<std::string_view, 3> kHeader{"%%matrixmarket", "matrix", "coordinate"};
constexpr std::array<std::string_view, 2> kFields{"real", "integer"};
constexpr std::string_view kSymmetry = "symmetric";

struct Size
{
    Index order;
    Offset count;
};

[[noreturn]] void refuse(const Lines &lines, const std::string &reason)
{
    throw Error(ErrorKind::BadFile, lines.where(), reason);
}

std::string lowered(std::string_view text)
{
    std::string lower(text);
    for (char &c : lower)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return lower;
}

bool known_header(std::span<const std::string_view> fields)
{
    if (fields.size() != kHeader.size() + 2)
    {
        return false;
    }
    const bool header = std::ranges::equal(fields.first(kHeader.size()), kHeader, {}, lowered);
    const bool field = std::ranges::find(kFields, lowered(fields[kHeader.size()])) != kFields.end();
    return header && field && lowered(fields.back()) == kSymmetry;
}

void check_header(Lines &lines)
{
    if (!lines.next() || !known_header(lines.fields()))
    {
        refuse(lines, "is not a real or integer symmetric coordinate Matrix Market file");
    }
}

bool next_record(Lines &lines)
{
    while (lines.next())
    {
        if (!lines.fields().empty() && !lines.fields().front().starts_with('%'))
        {
            return true;
        }
    }
    return false;
}

template <typename T> T bounded(const Lines &lines, std::string_view field, T lower, T upper)
{
    const std::optional<T> value = integer_of<T>(field);
    if (!value || *value < lower || *value > upper)
    {
        refuse(lines,
               "has '" + std::string(field) + "' outside " + text_of(lower) + " to " +
                   text_of(upper));
    }
    return *value;
}

Size size_of(Lines &lines)
{
    if (!next_record(lines) || lines.fields().size() != 3)
    {
        refuse(lines, "needs a size line of rows, columns and entries");
    }
    const std::span<const std::string_view> fields = lines.fields();
    const Index order = bounded<Index>(lines, fields[0], 1, kLargest);
    if (bounded<Index>(lines, fields[1], 1, kLargest) != order)
    {
        refuse(lines, "has a matrix that is not square");
    }
    const Offset most = Offset{order} * (Offset{order} + 1) / 2;
    return {.order = order, .count = bounded<Offset>(lines, fields[2], 0, most)};
}

Entry entry_of(const Lines &lines, Index order)
{
    const std::span<const std::string_view> fields = lines.fields();
    if (fields.size() != 3)
    {
        refuse(lines, "needs a row, a column and a value");
    }
    const std::optional<Real> value = number_of(fields[2]);
    if (!value || !std::isfinite(*value))
    {
        refuse(lines, "has value '" + std::string(fields[2]) + "', not a finite number");
    }
    const Index row = bounded<Index>(lines, fields[0], 1, order) - 1;
    const Index column = bounded<Index>(lines, fields[1], 1, order) - 1;
    if (row < column)
    {
        refuse(lines, "has an entry above the diagonal, where a symmetric file stores none");
    }
    return {.row = row, .column = column, .value = *value};
}

void check_repeats(const std::vector<Entry> &entries,
                   const std::vector<std::size_t> &numbers,
                   const std::string &file)
{
    std::vector<std::size_t> order(entries.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&](std::size_t k) { return place_of(entries[k]); });
    for (std::size_t k = 1; k < order.size(); ++k)
    {
        if (place_of(entries[order[k]]) == place_of(entries[order[k - 1]]))
        {
            throw Error(ErrorKind::BadFile,
                        "file '" + file + "' line " + text_of(numbers[order[k]]),
                        "repeats the entry of line " + text_of(numbers[order[k - 1]]));
        }
    }
}

}

linalg::Matrix read_market(std::istream &input, const std::string &file)
{
    Lines lines(input, file);
    check_header(lines);
    const Size size = size_of(lines);
    std::vector<Entry> entries;
    std::vector<std::size_t> numbers;
    for (Offset k = 0; k < size.count; ++k)
    {
        if (!next_record(lines))
        {
            refuse(lines, "ends after " + text_of(k) + " of " + text_of(size.count) + " entries");
        }
        entries.push_back(entry_of(lines, size.order));
        numbers.push_back(lines.number());
    }
    if (next_record(lines))
    {
        refuse(lines, "has more than " + text_of(size.count) + " entries");
    }
    check_repeats(entries, numbers, file);
    return assembled(size.order, std::move(entries));
}

}
