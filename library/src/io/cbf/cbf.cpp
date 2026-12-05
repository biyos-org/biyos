#include "io/cbf/cbf.hpp"

#include "core/events/stream.hpp"
#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/data.hpp"
#include "io/cbf/reader/instance.hpp"
#include "io/cbf/reader/keywords.hpp"
#include "io/cbf/reader/matrices/blocks.hpp"
#include "io/cbf/reader/structure.hpp"
#include "io/utils/lines.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"
#include "model/model.hpp"

#include <istream>
#include <string>

namespace biyos
{

namespace
{

using cbf::Body;
using cbf::Instance;
using cbf::Keyword;
using cbf::Spec;

bool next_keyword(Lines &lines)
{
    while (lines.next())
    {
        if (!lines.text().starts_with('#') && !lines.fields().empty())
        {
            return true;
        }
    }
    return false;
}

const Spec &spec_in(const Lines &lines)
{
    const Fields fields = lines.fields();
    const Spec *spec = cbf::spec_of(fields[0]);
    if (spec == nullptr)
    {
        bad_file(lines, "unknown keyword " + quote(fields[0]));
    }
    if (fields.size() > 1)
    {
        bad_file(lines, "the keyword " + std::string(spec->word) + " shares its line");
    }
    return *spec;
}

bool read_block(Stream stream, Body &body, Keyword keyword, Instance &instance)
{
    switch (keyword)
    {
    case Keyword::Version:
        cbf::read_version(body);
        return true;
    case Keyword::Powers:
        cbf::read_tables(body, instance.powers);
        return true;
    case Keyword::DualPowers:
        cbf::read_tables(body, instance.duals);
        return true;
    case Keyword::Sense:
        instance.sense = cbf::read_sense(body);
        return true;
    case Keyword::Variables:
        cbf::read_variables(body, instance);
        return true;
    case Keyword::Integers:
        cbf::read_integers(body, instance);
        return true;
    case Keyword::Constraints:
        cbf::read_constraints(body, instance);
        return true;
    case Keyword::ObjectiveTerms:
        cbf::read_objective_terms(body, instance);
        return true;
    case Keyword::ObjectiveConstant:
        cbf::read_objective_constant(body, instance);
        return true;
    case Keyword::Terms:
        cbf::read_terms(body, instance);
        return true;
    case Keyword::Constants:
        cbf::read_constants(body, instance);
        return true;
    case Keyword::MatrixVariables:
        cbf::read_matrix_variables(body, instance);
        return true;
    case Keyword::MatrixConstraints:
        cbf::read_matrix_constraints(body, instance);
        return true;
    case Keyword::ObjectiveMatrices:
        cbf::read_objective_matrices(body, instance);
        return true;
    case Keyword::Matrices:
        cbf::read_matrices(body, instance);
        return true;
    case Keyword::MatrixTerms:
        cbf::read_matrix_terms(body, instance);
        return true;
    case Keyword::MatrixConstants:
        cbf::read_matrix_constants(body, instance);
        return true;
    case Keyword::Change:
        inform(stream, body.lines(), "the instances from CHANGE on are skipped");
        return false;
    }
    return false;
}

void check_seen(const Lines &lines, const cbf::Order &order)
{
    const std::string where = "file '" + lines.file() + "'";
    if (!order.seen(Keyword::Version))
    {
        bad_file(where, "has no VER");
    }
    if (!order.seen(Keyword::Sense))
    {
        bad_file(where, "has no OBJSENSE");
    }
}

}

Model read_cbf(Stream stream, std::istream &input, const std::string &file)
{
    Lines lines(input, file);
    Instance instance;
    cbf::Order order;
    bool going = true;
    while (going && next_keyword(lines))
    {
        const Spec &spec = spec_in(lines);
        order.enter(lines, spec);
        Body body(lines, spec.word);
        going = read_block(stream, body, spec.keyword, instance);
    }
    check_seen(lines, order);
    return cbf::model_of(instance, file);
}

}
