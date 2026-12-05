#pragma once

#include "core/numbers.hpp"
#include "io/utils/lines.hpp"
#include "io/utils/records.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace biyos::cbf
{

class Body
{
  public:
    Body(Lines &lines, std::string_view keyword) noexcept;

    Fields next(std::size_t wanted);
    Offset integer(std::string_view field) const;
    Index count(std::string_view field) const;
    Index index(std::string_view field, Index size, std::string_view noun) const;
    Real value(std::string_view field) const;
    const Lines &lines() const noexcept;
    std::string_view keyword() const noexcept;

  private:
    void check_width(const Fields &fields, std::size_t wanted) const;
    std::string inside() const;

    Lines &lines_;
    std::string_view keyword_;
};

}
