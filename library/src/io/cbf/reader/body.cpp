#include "io/cbf/reader/body.hpp"

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "io/cbf/reader/keywords.hpp"
#include "io/utils/lines.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"

#include <charconv>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

namespace biyos::cbf
{

namespace
{

constexpr Offset kMostCount = (std::numeric_limits<Index>::max)();

}

Body::Body(Lines &lines, std::string_view keyword) noexcept : lines_(lines), keyword_(keyword) {}

Fields Body::next(std::size_t wanted)
{
    if (!lines_.next())
    {
        bad_file(lines_, "the file ends" + inside());
    }
    if (lines_.text().starts_with('#'))
    {
        bad_file(lines_, "a comment" + inside());
    }
    const Fields fields = lines_.fields();
    if (fields.empty())
    {
        bad_file(lines_, "an empty line" + inside());
    }
    check_width(fields, wanted);
    return fields;
}

void Body::check_width(const Fields &fields, std::size_t wanted) const
{
    if (fields.size() == 1 && spec_of(fields[0]) != nullptr)
    {
        bad_file(lines_,
                 quote(fields[0]) + " comes before " + std::string(keyword_) + " is complete");
    }
    if (fields.size() != wanted)
    {
        const std::string held = text_of(fields.size());
        bad_file(lines_, "the line holds " + held + " values, not " + text_of(wanted));
    }
}

Offset Body::integer(std::string_view field) const
{
    const bool plus = field.starts_with('+') && !field.substr(1).starts_with('-');
    const std::string_view digits = plus ? field.substr(1) : field;
    Offset value = 0;
    const char *last = digits.data() + digits.size();
    const std::from_chars_result result = std::from_chars(digits.data(), last, value);
    if (result.ec != std::errc() || result.ptr != last)
    {
        bad_file(lines_, quote(field) + " is not an integer");
    }
    return value;
}

Index Body::count(std::string_view field) const
{
    const Offset value = integer(field);
    if (value < 0 || value > kMostCount)
    {
        bad_file(lines_, quote(field) + " is not a count");
    }
    return static_cast<Index>(value);
}

Index Body::index(std::string_view field, Index size, std::string_view noun) const
{
    const Index value = count(field);
    if (value >= size)
    {
        bad_file(lines_,
                 std::string(noun) + " " + text_of(value) + " is not below " + text_of(size));
    }
    return value;
}

Real Body::value(std::string_view field) const
{
    return value_of(lines_, field);
}

std::string Body::inside() const
{
    return " inside " + std::string(keyword_);
}

const Lines &Body::lines() const noexcept
{
    return lines_;
}

std::string_view Body::keyword() const noexcept
{
    return keyword_;
}

}
