#include "linalg/market.hpp"

#include "linalg/matrix.hpp"
#include "tool.hpp"

#include <biyos/biyos.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <istream>
#include <numeric>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bench
{

namespace
{

constexpr std::array<std::string_view, 3> kHeader{"%%matrixmarket", "matrix", "coordinate"};
constexpr std::array<std::string_view, 2> kFields{"real", "integer"};
constexpr std::string_view kSymmetry = "symmetric";
constexpr std::string_view kBlanks = " \t\r\f\v";

struct Size
{
    BIYOS_index order;
    BIYOS_offset count;
};

class Lines
{
  public:
    Lines(std::istream &input, std::string file) : input_(input), file_(std::move(file)) {}

    bool next();
    std::size_t number() const noexcept { return number_; }
    std::span<const std::string_view> fields() const noexcept { return fields_; }
    std::string where(std::size_t number) const;
    std::string where() const { return where(number_); }

  private:
    std::istream &input_;
    std::string file_;
    std::string text_;
    std::vector<std::string_view> fields_;
    std::size_t number_ = 0;
};

bool Lines::next()
{
    fields_.clear();
    if (!std::getline(input_, text_))
    {
        if (input_.bad())
        {
            throw std::runtime_error("file '" + file_ + "': cannot be read");
        }
        return false;
    }
    ++number_;
    const std::string_view text = text_;
    std::size_t begin = text.find_first_not_of(kBlanks);
    while (begin != std::string_view::npos)
    {
        const std::size_t end = text.find_first_of(kBlanks, begin);
        fields_.push_back(text.substr(begin, end - begin));
        begin = text.find_first_not_of(kBlanks, end);
    }
    return true;
}

std::string Lines::where(std::size_t number) const
{
    const std::string file = "file '" + file_ + "'";
    return number == 0 ? file : file + " line " + std::to_string(number);
}

[[noreturn]] void refuse(const Lines &lines, const std::string &reason)
{
    throw std::runtime_error(lines.where() + ": " + reason);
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
        const std::string range = std::to_string(lower) + " to " + std::to_string(upper);
        refuse(lines, "has '" + std::string(field) + "' outside " + range);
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
    const BIYOS_index order = bounded<BIYOS_index>(lines, fields[0], 1, kLargest);
    if (bounded<BIYOS_index>(lines, fields[1], 1, kLargest) != order)
    {
        refuse(lines, "has a matrix that is not square");
    }
    const BIYOS_offset most = BIYOS_offset{order} * (BIYOS_offset{order} + 1) / 2;
    return {.order = order, .count = bounded<BIYOS_offset>(lines, fields[2], 0, most)};
}

Entry entry_of(const Lines &lines, BIYOS_index order)
{
    const std::span<const std::string_view> fields = lines.fields();
    if (fields.size() != 3)
    {
        refuse(lines, "needs a row, a column and a value");
    }
    const std::optional<double> value = number_of(fields[2]);
    if (!value)
    {
        refuse(lines, "has value '" + std::string(fields[2]) + "', not a finite number");
    }
    const BIYOS_index row = bounded<BIYOS_index>(lines, fields[0], 1, order) - 1;
    const BIYOS_index column = bounded<BIYOS_index>(lines, fields[1], 1, order) - 1;
    if (row < column)
    {
        refuse(lines, "has an entry above the diagonal, where a symmetric file stores none");
    }
    return {.row = row, .column = column, .value = *value};
}

void check_repeats(const Lines &lines,
                   const std::vector<Entry> &entries,
                   const std::vector<std::size_t> &numbers)
{
    std::vector<std::size_t> order(entries.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    const auto place = [&](std::size_t k) { return place_of(entries[k]); };
    std::ranges::stable_sort(order, {}, place);
    for (std::size_t k = 1; k < order.size(); ++k)
    {
        if (place(order[k]) == place(order[k - 1]))
        {
            const std::string first = std::to_string(numbers[order[k - 1]]);
            throw std::runtime_error(lines.where(numbers[order[k]]) +
                                     ": repeats the entry of line " + first);
        }
    }
}

}

Matrix read_market(std::istream &input, const std::string &file)
{
    Lines lines(input, file);
    check_header(lines);
    const Size size = size_of(lines);
    std::vector<Entry> entries;
    std::vector<std::size_t> numbers;
    for (BIYOS_offset k = 0; k < size.count; ++k)
    {
        if (!next_record(lines))
        {
            const std::string counts = std::to_string(k) + " of " + std::to_string(size.count);
            refuse(lines, "ends after " + counts + " entries");
        }
        entries.push_back(entry_of(lines, size.order));
        numbers.push_back(lines.number());
    }
    if (next_record(lines))
    {
        refuse(lines, "has more than " + std::to_string(size.count) + " entries");
    }
    check_repeats(lines, entries, numbers);
    return assembled(size.order, std::move(entries));
}

}
