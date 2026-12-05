#pragma once

#include "io/utils/lines.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace biyos::cbf
{

enum class Keyword
{
    Version,
    Powers,
    DualPowers,
    Sense,
    MatrixVariables,
    Variables,
    Integers,
    MatrixConstraints,
    Constraints,
    ObjectiveMatrices,
    ObjectiveTerms,
    ObjectiveConstant,
    Matrices,
    Terms,
    Constants,
    MatrixTerms,
    MatrixConstants,
    Change,
};

struct Spec
{
    std::string_view word;
    Keyword keyword;
    int group;
    int rank;
    bool semidefinite;
};

inline constexpr std::array kSpecs{
    Spec{"VER", Keyword::Version, 0, 0, false},
    Spec{"POWCONES", Keyword::Powers, 1, 0, false},
    Spec{"POW*CONES", Keyword::DualPowers, 1, 0, false},
    Spec{"OBJSENSE", Keyword::Sense, 2, 0, false},
    Spec{"PSDVAR", Keyword::MatrixVariables, 2, 1, true},
    Spec{"VAR", Keyword::Variables, 2, 1, false},
    Spec{"INT", Keyword::Integers, 2, 2, false},
    Spec{"PSDCON", Keyword::MatrixConstraints, 2, 2, true},
    Spec{"CON", Keyword::Constraints, 2, 2, false},
    Spec{"OBJFCOORD", Keyword::ObjectiveMatrices, 3, 0, true},
    Spec{"OBJACOORD", Keyword::ObjectiveTerms, 3, 0, false},
    Spec{"OBJBCOORD", Keyword::ObjectiveConstant, 3, 0, false},
    Spec{"FCOORD", Keyword::Matrices, 3, 0, true},
    Spec{"ACOORD", Keyword::Terms, 3, 0, false},
    Spec{"BCOORD", Keyword::Constants, 3, 0, false},
    Spec{"HCOORD", Keyword::MatrixTerms, 3, 0, true},
    Spec{"DCOORD", Keyword::MatrixConstants, 3, 0, true},
    Spec{"CHANGE", Keyword::Change, 3, 0, false},
};

const Spec *spec_of(std::string_view word) noexcept;

class Order
{
  public:
    void enter(const Lines &lines, const Spec &spec);
    bool seen(Keyword keyword) const noexcept;

  private:
    std::array<bool, kSpecs.size()> seen_{};
    int group_ = 0;
    int rank_ = 0;
    std::string_view last_;
};

}
