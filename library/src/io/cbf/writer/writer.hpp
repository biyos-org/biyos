#pragma once

#include "core/events/stream.hpp"
#include "io/cbf/writer/columns.hpp"
#include "io/cbf/writer/rows.hpp"
#include "io/cbf/writer/tables.hpp"
#include "model/model.hpp"

#include <ostream>
#include <string>

namespace biyos::cbf
{

class Plan
{
  public:
    explicit Plan(const Model &model);

    void print(std::ostream &output) const;
    void report(Stream stream, const std::string &file) const;

  private:
    void print_objective(std::ostream &output) const;
    void print_integers(std::ostream &output) const;
    void print_terms(std::ostream &output) const;
    void print_constants(std::ostream &output) const;

    const Model &model_;
    Columns columns_;
    Rows rows_;
    Tables tables_;
};

}
