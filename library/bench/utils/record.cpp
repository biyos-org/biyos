#include "utils/record.hpp"

#include "core/events/format.hpp"
#include "core/numbers.hpp"

#include <cmath>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>

namespace biyos::bench
{

namespace
{

std::string json_string(std::string_view text)
{
    std::string line;
    append_quoted(line, text);
    return line;
}

std::string json_number(Real value)
{
    if (std::isnan(value))
    {
        return "NaN";
    }
    if (std::isinf(value))
    {
        return value < 0 ? "-Infinity" : "Infinity";
    }
    std::ostringstream text;
    text << value;
    return text.str();
}

struct Plain
{
    std::ostream &out;

    void operator()(Offset value) const { out << value; }
    void operator()(Real value) const { out << value; }
    void operator()(std::string_view value) const { out << value; }
};

struct Json
{
    std::ostream &out;

    void operator()(Offset value) const { out << value; }
    void operator()(Real value) const { out << json_number(value); }
    void operator()(std::string_view value) const { out << json_string(value); }
};

void print_lines(const Figures &figures, std::ostream &out)
{
    for (const auto &[name, figure] : figures)
    {
        out << name << ' ';
        std::visit(Plain{out}, figure);
        out << '\n';
    }
}

void print_object(const Figures &figures, std::ostream &out)
{
    std::string_view separator;
    out << '{';
    for (const auto &[name, figure] : figures)
    {
        out << separator << json_string(name) << ": ";
        std::visit(Json{out}, figure);
        separator = ", ";
    }
    out << '}';
}

}

void print(const Record &record, std::ostream &out)
{
    print_lines(record.times, out);
    print_lines(record.figures, out);
    if (!record.detail.empty())
    {
        out << record.detail << '\n';
    }
    out << "{\"outcome\": " << json_string(record.outcome.name) << ", \"times\": ";
    print_object(record.times, out);
    out << ", \"figures\": ";
    print_object(record.figures, out);
    out << ", \"detail\": " << json_string(record.detail) << "}\n";
}

}
