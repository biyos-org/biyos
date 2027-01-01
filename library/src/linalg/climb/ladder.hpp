#pragma once

#include "core/numbers.hpp"

#include <optional>

namespace biyos::linalg
{

class Ladder
{
  public:
    static constexpr Real kLimit = 0.01;

    void prepare(Offset planned) noexcept;
    void serve(Offset solves, Offset least) noexcept;
    void weigh(Offset strict) noexcept;
    void climbed(Offset work, bool trusted) noexcept;

    Offset price() const noexcept;
    bool dear() const noexcept;

    static std::optional<Real> first(Real u) noexcept;
    static Index corrections(Real drift) noexcept;
    std::optional<Real> next(Real weak, std::optional<Real> drift, Real u) noexcept;

  private:
    struct Mean
    {
        Offset sum = 0;
        Index count = 0;

        void add(Offset work) noexcept;
        Offset of(Offset unseen) const noexcept;
    };

    Offset climb() const noexcept;
    Offset stake() const noexcept;
    Offset gain() const noexcept;
    Offset patience() const noexcept;

    Offset planned_ = 0;
    Offset strict_ = 0;
    Offset solves_ = 0;
    Offset excess_ = 0;
    Offset waste_ = 0;
    Mean good_;
    Mean bad_;
    Index streak_ = 0;
    Index overruns_ = 0;
    bool trusted_ = false;
    bool weak_ = false;
    std::optional<Real> before_;
    std::optional<Real> fall_;
};

}
