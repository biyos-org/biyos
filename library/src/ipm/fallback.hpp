#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/outcome.hpp"

#include <optional>

namespace biyos::ipm
{

class Fallback
{
  public:
    bool held() const noexcept;
    bool spent(Index iteration) const noexcept;
    Index last() const noexcept;
    bool excused() const noexcept;
    bool yields(const Outcome &later, Claim claim) const noexcept;
    Claim claim() const noexcept;
    bool saddle() const noexcept;
    bool refuted() const noexcept;
    bool doubtful() const noexcept;
    bool definite() const noexcept;
    const Iterate &iterate() const noexcept;
    void hold(Outcome outcome, Claim claim, Index limit) noexcept;
    void leave(Outcome saddle, Index limit) noexcept;
    void refute(Index limit) noexcept;
    void swap(Outcome &outcome) noexcept;
    void allow(Index limit) noexcept;
    void prolong(Index limit) noexcept;
    void reopen(Index limit) noexcept;
    void extend(Index limit) noexcept;
    Outcome take(const stopping::Report &last, Index iterations);

  private:
    std::optional<Outcome> outcome_;
    Claim claim_ = Claim::None;
    Index limit_ = 0;
    bool extended_ = false;
    bool left_ = false;
};

}
