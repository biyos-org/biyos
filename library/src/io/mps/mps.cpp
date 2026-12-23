#include "io/mps/mps.hpp"

#include "core/events/stream.hpp"
#include "io/draft/draft.hpp"
#include "io/mps/readers/bounds.hpp"
#include "io/mps/readers/columns.hpp"
#include "io/mps/readers/indicators.hpp"
#include "io/mps/readers/pairs.hpp"
#include "io/mps/readers/rows.hpp"
#include "io/mps/readers/sets.hpp"
#include "io/mps/readers/values.hpp"
#include "io/mps/readers/vectors.hpp"
#include "io/mps/sections.hpp"
#include "io/utils/lines.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"
#include "model/model.hpp"

#include <array>
#include <cstddef>
#include <istream>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace biyos
{

namespace
{

constexpr std::array<std::size_t, 6> kStarts{1, 4, 14, 24, 39, 49};

std::span<const std::size_t> starts_of(std::string_view text)
{
    const std::string_view first = text.substr(kStarts[0], kStarts[1] - kStarts[0]);
    return std::span(kStarts).subspan(trimmed(first).empty() ? 1 : 0);
}

class MpsReader
{
  public:
    MpsReader(Stream stream, std::istream &input, const std::string &file, MpsForm form);

    Model read();

  private:
    bool skipped() const noexcept;
    void header();
    void enter(Section section);
    void check_quadratic(const std::string &word) const;
    void leave();
    void read_name();
    void read_sense(std::string_view word);
    void split_fixed();
    void data();
    void rest();

    Stream stream_;
    Lines lines_;
    MpsForm form_;
    Draft draft_;
    Section section_ = Section::None;
    bool sensed_ = false;
    Columns columns_;
    Vectors rhs_{"RHS"};
    Vectors ranges_{"RANGES"};
    Vectors bounds_{"BOUNDS"};
    Pairs pairs_;
    Sets sets_;
};

MpsReader::MpsReader(Stream stream, std::istream &input, const std::string &file, MpsForm form)
    : stream_(stream), lines_(input, file), form_(form)
{
}

Model MpsReader::read()
{
    while (section_ != Section::End && lines_.next())
    {
        if (skipped())
        {
            continue;
        }
        const char first = lines_.text().front();
        if (first == ' ' || first == '\t')
        {
            split_fixed();
            data();
        }
        else
        {
            header();
        }
    }
    if (lines_.number() == 0)
    {
        bad_file(lines_, "is empty");
    }
    if (section_ != Section::End)
    {
        bad_file(lines_, "the file ends without ENDATA");
    }
    rest();
    return build(draft_);
}

bool MpsReader::skipped() const noexcept
{
    return lines_.fields().empty() || lines_.text().front() == '*';
}

void MpsReader::header()
{
    const std::string_view word = lines_.fields().front();
    const std::optional<Section> section = section_of(word);
    if (!section)
    {
        unsupported(lines_, "section " + std::string(word));
    }
    enter(*section);
    if (*section == Section::Name)
    {
        read_name();
        return;
    }
    if (*section == Section::Sense && lines_.fields().size() == 2)
    {
        read_sense(lines_.fields()[1]);
        return;
    }
    if (lines_.fields().size() > 1)
    {
        bad_file(lines_, "section " + std::string(word) + " takes no field");
    }
}

void MpsReader::enter(Section section)
{
    const std::string word(word_of(section));
    if (section <= section_)
    {
        bad_file(lines_, "section " + word + " is out of order");
    }
    for (const Section needed : {Section::Name, Section::Rows, Section::Columns})
    {
        if (section_ < needed && needed < section)
        {
            bad_file(lines_, "section " + word + " comes before " + std::string(word_of(needed)));
        }
    }
    if (section_ < Section::Rhs && Section::Rhs < section)
    {
        warn(stream_, lines_, "the file has no RHS section, so every right-hand side is 0");
    }
    if (section == Section::Triangle || section == Section::Matrix)
    {
        check_quadratic(word);
    }
    leave();
    section_ = section;
}

void MpsReader::check_quadratic(const std::string &word) const
{
    if (section_ == Section::Triangle)
    {
        bad_file(lines_, "section " + word + " repeats the quadratic objective");
    }
    if (!objective_row(draft_))
    {
        bad_file(lines_, "section " + word + " needs an objective row");
    }
}

void MpsReader::leave()
{
    if (section_ == Section::Columns)
    {
        columns_.close(lines_);
    }
    if (section_ == Section::Bounds)
    {
        warn_negative(stream_, lines_, draft_);
    }
    if (section_ == Section::Triangle)
    {
        pairs_.close_triangle(lines_, draft_);
    }
    if (section_ == Section::Matrix)
    {
        pairs_.close_matrix(lines_, draft_);
    }
}

void MpsReader::read_name()
{
    const std::string_view name = trimmed(lines_.text().substr(word_of(Section::Name).size()));
    if (!name.empty())
    {
        check_name(lines_, name);
        draft_.name = std::string(name);
    }
}

void MpsReader::read_sense(std::string_view word)
{
    if (sensed_)
    {
        bad_file(lines_, "the objective sense is given twice");
    }
    draft_.sense = sense_of(lines_, word);
    sensed_ = true;
}

void MpsReader::split_fixed()
{
    const bool marker = section_ == Section::Columns && marker_line(lines_.fields());
    if (form_ == MpsForm::Free || section_ == Section::Sense || marker)
    {
        return;
    }
    lines_.split(starts_of(lines_.text()));
}

void MpsReader::data()
{
    switch (section_)
    {
    case Section::None:
        bad_file(lines_, "a data line comes before NAME");
    case Section::Name:
        bad_file(lines_, "a data line follows NAME");
    case Section::Sense:
        if (lines_.fields().size() != 1)
        {
            bad_file(lines_, "an objective sense is one word");
        }
        read_sense(lines_.fields().front());
        return;
    case Section::Rows:
        read_row(lines_, draft_);
        return;
    case Section::Columns:
        columns_.read(lines_, draft_);
        return;
    case Section::Rhs:
        read_rhs(stream_, lines_, rhs_, draft_);
        return;
    case Section::Ranges:
        read_range(stream_, lines_, ranges_, draft_);
        return;
    case Section::Bounds:
        read_bound(stream_, lines_, bounds_, draft_);
        return;
    case Section::Triangle:
    case Section::Matrix:
        pairs_.read(lines_, draft_);
        return;
    case Section::Sets:
        sets_.read(lines_, draft_);
        return;
    case Section::Indicators:
        read_indicator(lines_, draft_);
        return;
    case Section::End:
        break;
    }
    bad_file(lines_, "a data line follows ENDATA");
}

void MpsReader::rest()
{
    while (lines_.next())
    {
        if (!skipped())
        {
            bad_file(lines_, "a line follows ENDATA");
        }
    }
}

}

Model read_mps(Stream stream, std::istream &input, const std::string &file, MpsForm form)
{
    return MpsReader(stream, input, file, form).read();
}

}
