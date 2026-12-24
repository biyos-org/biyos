#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "model/model.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/extended/columns.hpp"
#include "relax/extended/layout.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::relax
{

class Updater
{
  public:
    Updater(const Layout &layout, const Model &model);

    void apply(const Layout &layout,
               std::span<const Real> lower,
               std::span<const Real> upper,
               Model &model);

  private:
    void track(const Product &product, const Model &model);
    void read(std::span<const Real> lower, std::span<const Real> upper);
    void bound(const Columns &columns);
    void bend(std::span<const Product> products);
    void write(Model &model) const;
    template <std::size_t Factors> void add(const Row<Factors> &row);

    std::vector<Interval> boxes_;
    std::vector<Index> columns_;
    std::vector<Variable> variables_;
    std::vector<Index> rows_;
    std::vector<Constraint> records_;
    std::vector<Offset> terms_;
    std::vector<Real> coefficients_;
};

}
