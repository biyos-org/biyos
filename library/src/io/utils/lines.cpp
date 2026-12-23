#include "io/utils/lines.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/chars.hpp"
#include "core/text/text.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <istream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace biyos
{

namespace
{

constexpr std::string_view kBlanks = " \t\r\f\v";

bool starts_number(std::string_view body) noexcept
{
    return !body.empty() && (body.front() == '.' || (body.front() >= '0' && body.front() <= '9'));
}

}

Lines::Lines(std::istream &input, std::string file) : input_(input), file_(std::move(file)) {}

bool Lines::next()
{
    fields_.clear();
    if (!std::getline(input_, text_))
    {
        if (input_.bad())
        {
            throw Error(ErrorKind::FileAccess, "file '" + file_ + "'", "cannot be read");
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

void Lines::split(std::span<const std::size_t> starts)
{
    fields_.clear();
    const std::string_view text = text_;
    for (std::size_t k = 0; k < starts.size(); ++k)
    {
        const std::size_t begin = (std::min)(starts[k], text.size());
        const bool last = k + 1 == starts.size();
        const std::size_t width = last ? std::string_view::npos : starts[k + 1] - starts[k];
        fields_.push_back(trimmed(text.substr(begin, width)));
    }
    while (!fields_.empty() && fields_.back().empty())
    {
        fields_.pop_back();
    }
}

std::size_t Lines::number() const noexcept
{
    return number_;
}

std::string_view Lines::text() const noexcept
{
    return text_;
}

std::span<const std::string_view> Lines::fields() const noexcept
{
    return fields_;
}

const std::string &Lines::file() const noexcept
{
    return file_;
}

std::string Lines::where() const
{
    return where(number_);
}

std::string Lines::where(std::size_t line) const
{
    const std::string file = "file '" + file_ + "'";
    return line == 0 ? file : file + " line " + text_of(line);
}

std::string_view trimmed(std::string_view text) noexcept
{
    const std::size_t begin = text.find_first_not_of(kBlanks);
    if (begin == std::string_view::npos)
    {
        return {};
    }
    return text.substr(begin, text.find_last_not_of(kBlanks) + 1 - begin);
}

std::optional<Real> number_of(std::string_view field)
{
    const bool plus = field.starts_with('+');
    const std::string_view digits = plus ? field.substr(1) : field;
    const std::string_view body = !plus && digits.starts_with('-') ? digits.substr(1) : digits;
    if (!starts_number(body))
    {
        return std::nullopt;
    }
    Real value = 0.0;
    const char *last = digits.data() + digits.size();
    const std::from_chars_result result = text::from_chars(digits.data(), last, value);
    if (result.ec != std::errc() || result.ptr != last)
    {
        return std::nullopt;
    }
    return value;
}

}
