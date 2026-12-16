#include "biyos/biyos.h"
#include "capi/utils/entry.hpp"
#include "expr/graph/node.hpp"
#include "handles.hpp"
#include "model/compare/compare.hpp"
#include "operators.hpp"
#include "sample.hpp"
#include "tolerance.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Operator;
using biyos::test::Arity;
using biyos::test::arity_of;
using biyos::test::below;
using biyos::test::build_sample;
using biyos::test::Engine;
using biyos::test::Env;
using biyos::test::kConeTolerances;
using biyos::test::kConstraintTolerances;
using biyos::test::kVariableTolerances;
using biyos::test::Model;
using biyos::test::operator_code;
using biyos::test::operator_count;
using biyos::test::takes_condition;
using biyos::test::ToleranceFamily;

using Counter = BIYOS_status (*)(const BIYOS_model *, BIYOS_index *);
using Getter = decltype(&BIYOS_getvarnamerg);
using Setter = decltype(&BIYOS_setvarnamesp);

constexpr std::array<std::uint32_t, 8> kSeeds{1, 2, 3, 5, 8, 13, 21, 34};
constexpr int kDepth = 4;
constexpr int kComparators = BIYOS_OP_NE - BIYOS_OP_LE + 1;

struct Program
{
    std::vector<BIYOS_offset> counts;
    std::vector<BIYOS_int> codes;
    std::vector<BIYOS_offset> arguments;
    std::vector<BIYOS_real> values;
};

struct Writer
{
    Engine &engine;
    BIYOS_index variables;
    BIYOS_offset held;
    std::vector<BIYOS_offset> kept;
    Program program;
};

struct NameFamily
{
    Counter count;
    Getter get;
    Setter set;
};

const std::array kNameFamilies{
    NameFamily{
        .count = BIYOS_getnvar,
        .get = BIYOS_getvarnamerg,
        .set = BIYOS_setvarnamesp,
    },
    NameFamily{
        .count = BIYOS_getnfun,
        .get = BIYOS_getfunnamerg,
        .set = BIYOS_setfunnamesp,
    },
    NameFamily{
        .count = BIYOS_getncon,
        .get = BIYOS_getconnamerg,
        .set = BIYOS_setconnamesp,
    },
    NameFamily{
        .count = BIYOS_getnobj,
        .get = BIYOS_getobjnamerg,
        .set = BIYOS_setobjnamesp,
    },
    NameFamily{
        .count = BIYOS_getnsos,
        .get = BIYOS_getsosnamerg,
        .set = BIYOS_setsosnamesp,
    },
    NameFamily{
        .count = BIYOS_getncone,
        .get = BIYOS_getconenamerg,
        .set = BIYOS_setconenamesp,
    },
};

std::vector<std::uint64_t> bits_of(const std::vector<double> &values)
{
    std::vector<std::uint64_t> bits;
    bits.reserve(values.size());
    for (const double value : values)
    {
        bits.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return bits;
}

std::size_t at(BIYOS_offset n)
{
    return static_cast<std::size_t>(n);
}

BIYOS_index count_of(const Model &model, Counter count)
{
    BIYOS_index n = -1;
    EXPECT_EQ(count(model.get(), &n), BIYOS_OK);
    return n;
}

BIYOS_offset graph_size(const Model &model)
{
    return model.get()->model().graph().size();
}

double value(Engine &engine)
{
    if (below(engine, 10) == 0)
    {
        return -0.0;
    }
    return (below(engine, 9) - 4) / 2.0;
}

void put(Writer &writer, int code, BIYOS_offset argument)
{
    writer.program.codes.push_back(code);
    writer.program.arguments.push_back(argument);
}

void put_value(Writer &writer, double value)
{
    writer.program.values.push_back(value);
}

void put_leaf(Writer &writer)
{
    Engine &engine = writer.engine;
    const int choice = below(engine, 8);
    if (choice == 0)
    {
        put(writer, BIYOS_OP_CONST, 0);
        put_value(writer, value(engine));
        return;
    }
    if (choice == 1 && writer.held > 0)
    {
        put(writer, BIYOS_OP_NODE, below(engine, static_cast<int>(writer.held)));
        return;
    }
    if (choice == 2 && !writer.kept.empty())
    {
        const auto n = static_cast<int>(writer.kept.size());
        put(writer, BIYOS_OP_REF, writer.kept[at(below(engine, n))]);
        return;
    }
    put(writer, BIYOS_OP_VAR, below(engine, writer.variables));
}

int random_code(Engine &engine)
{
    if (below(engine, 3) > 0)
    {
        return below(engine, 2) == 0 ? BIYOS_OP_SUM : BIYOS_OP_PROD;
    }
    return operator_code(BIYOS_OP_NEG, below(engine, operator_count(BIYOS_OP_NEG)));
}

int arity(Engine &engine, int code)
{
    const Arity children = arity_of(static_cast<Operator>(code));
    return children.listed ? children.least + below(engine, 3) : children.least;
}

void put_values(Writer &writer, int code, int n)
{
    Engine &engine = writer.engine;
    if (code == BIYOS_OP_SUM)
    {
        for (int k = 0; k <= n; ++k)
        {
            put_value(writer, value(engine));
        }
    }
    if (code == BIYOS_OP_PROD)
    {
        put_value(writer, value(engine));
    }
    if (code == BIYOS_OP_CPOW)
    {
        put_value(writer, below(engine, 2) == 0 ? 2.0 : value(engine));
    }
    if (code == BIYOS_OP_SPOW)
    {
        put_value(writer, (1 + below(engine, 8)) / 4.0);
    }
}

void put_keep(Writer &writer)
{
    writer.kept.push_back(static_cast<BIYOS_offset>(writer.program.codes.size()));
    put(writer, BIYOS_OP_KEEP, 1);
}

void put_tree(Writer &writer, int depth);

void put_condition(Writer &writer, int depth)
{
    put_tree(writer, depth);
    put_tree(writer, depth);
    put(writer, BIYOS_OP_LE + below(writer.engine, kComparators), 2);
}

void put_tree(Writer &writer, int depth)
{
    if (depth == 0 || below(writer.engine, 4) == 0)
    {
        put_leaf(writer);
        return;
    }
    const int code = random_code(writer.engine);
    const int n = arity(writer.engine, code);
    for (int k = 0; k < n; ++k)
    {
        if (takes_condition(static_cast<Operator>(code), k))
        {
            put_condition(writer, depth - 1);
        }
        else
        {
            put_tree(writer, depth - 1);
        }
    }
    put(writer, code, n);
    put_values(writer, code, n);
    if (below(writer.engine, 4) == 0)
    {
        put_keep(writer);
    }
}

Program random_program(const Model &model, Engine &engine, int n)
{
    Writer writer{
        .engine = engine,
        .variables = count_of(model, BIYOS_getnvar),
        .held = graph_size(model),
        .kept = {},
        .program = {},
    };
    for (int k = 0; k < n; ++k)
    {
        const std::size_t before = writer.program.codes.size();
        put_tree(writer, kDepth);
        const std::size_t after = writer.program.codes.size();
        writer.program.counts.push_back(static_cast<BIYOS_offset>(after - before));
    }
    return std::move(writer.program);
}

std::vector<BIYOS_offset> add_program(const Model &model, const Program &program)
{
    const auto n = static_cast<int>(program.counts.size());
    std::vector<BIYOS_offset> nodes(at(n), -1);
    const BIYOS_status status = BIYOS_addexpr(model.get(),
                                              n,
                                              program.counts.data(),
                                              program.codes.data(),
                                              program.arguments.data(),
                                              program.values.data(),
                                              nodes.data());
    EXPECT_EQ(status, BIYOS_OK);
    return nodes;
}

std::vector<BIYOS_offset> add_random(const Model &model, Engine &engine, int n)
{
    const int first = 1 + below(engine, n);
    std::vector<BIYOS_offset> tops = add_program(model, random_program(model, engine, first));
    if (first < n)
    {
        const std::vector<BIYOS_offset> more =
            add_program(model, random_program(model, engine, n - first));
        tops.insert(tops.end(), more.begin(), more.end());
    }
    return tops;
}

std::vector<BIYOS_index> shuffled(Engine &engine, BIYOS_index n)
{
    std::vector<BIYOS_index> order;
    for (BIYOS_index k = 0; k < n; ++k)
    {
        order.push_back(k);
        std::swap(order.back(), order[at(below(engine, k + 1))]);
    }
    return order;
}

void attach(const Model &model,
            const std::vector<BIYOS_index> &functions,
            const std::vector<BIYOS_offset> &nodes)
{
    const auto n = static_cast<BIYOS_index>(functions.size());
    ASSERT_EQ(BIYOS_attachexprsp(model.get(), n, functions.data(), nodes.data()), BIYOS_OK);
}

BIYOS_offset pick(Engine &engine, const std::vector<BIYOS_offset> &tops)
{
    return tops[at(below(engine, static_cast<int>(tops.size())))];
}

void attach_all(const Model &model, Engine &engine, const std::vector<BIYOS_offset> &tops)
{
    const std::vector<BIYOS_index> order = shuffled(engine, count_of(model, BIYOS_getnfun));
    std::vector<BIYOS_index> functions;
    std::vector<BIYOS_offset> nodes;
    for (std::size_t k = 0; k < order.size(); ++k)
    {
        if (k < tops.size() || below(engine, 2) == 0)
        {
            functions.push_back(order[k]);
            nodes.push_back(k < tops.size() ? tops[k] : pick(engine, tops));
        }
    }
    attach(model, functions, nodes);
}

void attach_again(const Model &model, Engine &engine, const std::vector<BIYOS_offset> &tops)
{
    const BIYOS_index n = count_of(model, BIYOS_getnfun);
    std::vector<BIYOS_index> functions;
    std::vector<BIYOS_offset> nodes;
    for (BIYOS_index k = 0; k < n; ++k)
    {
        if (below(engine, 3) == 0)
        {
            functions.push_back(k);
            nodes.push_back(pick(engine, tops));
        }
    }
    attach(model, functions, nodes);
}

void copy_variables(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnvar);
    std::vector<BIYOS_int> kinds(at(n));
    std::vector<BIYOS_real> lower(at(n));
    std::vector<BIYOS_real> upper(at(n));
    const BIYOS_status read =
        BIYOS_getvarrg(from.get(), 0, n, kinds.data(), lower.data(), upper.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added =
        BIYOS_addvar(to.get(), n, kinds.data(), lower.data(), upper.data(), nullptr);
    ASSERT_EQ(added, BIYOS_OK);
}

void copy_functions(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnfun);
    std::vector<BIYOS_real> constants(at(n));
    ASSERT_EQ(BIYOS_getcstrg(from.get(), 0, n, constants.data()), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(to.get(), n, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_setcstrg(to.get(), 0, n, constants.data()), BIYOS_OK);
}

void copy_linear(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnfun);
    BIYOS_offset nnz = -1;
    ASSERT_EQ(BIYOS_getnrlintermrg(from.get(), 0, n, &nnz), BIYOS_OK);
    std::vector<BIYOS_offset> counts(at(n));
    std::vector<BIYOS_index> variables(at(nnz));
    std::vector<BIYOS_real> values(at(nnz));
    const BIYOS_status read =
        BIYOS_getrlintermrg(from.get(), 0, n, nnz, counts.data(), variables.data(), values.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added =
        BIYOS_addrlintermrg(to.get(), 0, n, counts.data(), variables.data(), values.data());
    ASSERT_EQ(added, BIYOS_OK);
}

void copy_pairs(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnfun);
    BIYOS_offset nnz = -1;
    ASSERT_EQ(BIYOS_getnquadtermrg(from.get(), 0, n, &nnz), BIYOS_OK);
    std::vector<BIYOS_offset> counts(at(n));
    std::vector<BIYOS_index> rows(at(nnz));
    std::vector<BIYOS_index> columns(at(nnz));
    std::vector<BIYOS_real> values(at(nnz));
    const BIYOS_status read = BIYOS_getquadtermrg(from.get(),
                                                  0,
                                                  n,
                                                  nnz,
                                                  counts.data(),
                                                  rows.data(),
                                                  columns.data(),
                                                  values.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added = BIYOS_addquadtermrg(to.get(),
                                                   0,
                                                   n,
                                                   counts.data(),
                                                   rows.data(),
                                                   columns.data(),
                                                   values.data());
    ASSERT_EQ(added, BIYOS_OK);
}

Program read_expressions(const Model &model)
{
    const BIYOS_index n = count_of(model, BIYOS_getnfun);
    BIYOS_offset nnz = -1;
    BIYOS_offset nval = -1;
    EXPECT_EQ(BIYOS_getnexprrg(model.get(), 0, n, &nnz, &nval), BIYOS_OK);
    Program read{
        .counts = std::vector<BIYOS_offset>(at(n)),
        .codes = std::vector<BIYOS_int>(at(nnz)),
        .arguments = std::vector<BIYOS_offset>(at(nnz)),
        .values = std::vector<BIYOS_real>(at(nval)),
    };
    const BIYOS_status status = BIYOS_getexprrg(model.get(),
                                                0,
                                                n,
                                                nnz,
                                                nval,
                                                read.counts.data(),
                                                read.codes.data(),
                                                read.arguments.data(),
                                                read.values.data());
    EXPECT_EQ(status, BIYOS_OK);
    return read;
}

void copy_expressions(const Model &from, const Model &to)
{
    const std::vector<BIYOS_offset> nodes = add_program(to, read_expressions(from));
    const auto n = static_cast<BIYOS_index>(nodes.size());
    ASSERT_EQ(BIYOS_attachexprrg(to.get(), 0, n, nodes.data()), BIYOS_OK);
}

void copy_constraints(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getncon);
    std::vector<BIYOS_index> functions(at(n));
    std::vector<BIYOS_real> lower(at(n));
    std::vector<BIYOS_real> upper(at(n));
    const BIYOS_status read =
        BIYOS_getconrg(from.get(), 0, n, functions.data(), lower.data(), upper.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added =
        BIYOS_addcon(to.get(), n, functions.data(), lower.data(), upper.data(), nullptr);
    ASSERT_EQ(added, BIYOS_OK);
}

void copy_objectives(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnobj);
    std::vector<BIYOS_index> functions(at(n));
    std::vector<BIYOS_int> senses(at(n));
    std::vector<BIYOS_int> priorities(at(n));
    std::vector<BIYOS_real> weights(at(n));
    const BIYOS_status read = BIYOS_getobjrg(from.get(),
                                             0,
                                             n,
                                             functions.data(),
                                             senses.data(),
                                             priorities.data(),
                                             weights.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added = BIYOS_addobj(to.get(),
                                            n,
                                            functions.data(),
                                            senses.data(),
                                            priorities.data(),
                                            weights.data(),
                                            nullptr);
    ASSERT_EQ(added, BIYOS_OK);
}

void copy_special_ordered_sets(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnsos);
    BIYOS_offset nnz = -1;
    ASSERT_EQ(BIYOS_getnsosvarrg(from.get(), 0, n, &nnz), BIYOS_OK);
    std::vector<BIYOS_int> kinds(at(n));
    std::vector<BIYOS_offset> counts(at(n));
    std::vector<BIYOS_index> variables(at(nnz));
    std::vector<BIYOS_real> weights(at(nnz));
    const BIYOS_status read = BIYOS_getsosrg(from.get(),
                                             0,
                                             n,
                                             nnz,
                                             kinds.data(),
                                             counts.data(),
                                             variables.data(),
                                             weights.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added = BIYOS_addsos(to.get(),
                                            n,
                                            kinds.data(),
                                            counts.data(),
                                            variables.data(),
                                            weights.data(),
                                            nullptr);
    ASSERT_EQ(added, BIYOS_OK);
}

void copy_cones(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getncone);
    BIYOS_offset nnz = -1;
    BIYOS_offset nprm = -1;
    ASSERT_EQ(BIYOS_getnconefunrg(from.get(), 0, n, &nnz), BIYOS_OK);
    ASSERT_EQ(BIYOS_getnconeprmrg(from.get(), 0, n, &nprm), BIYOS_OK);
    std::vector<BIYOS_int> kinds(at(n));
    std::vector<BIYOS_offset> counts(at(n));
    std::vector<BIYOS_index> functions(at(nnz));
    std::vector<BIYOS_offset> parameter_counts(at(n));
    std::vector<BIYOS_real> parameters(at(nprm));
    const BIYOS_status members =
        BIYOS_getconerg(from.get(), 0, n, nnz, kinds.data(), counts.data(), functions.data());
    ASSERT_EQ(members, BIYOS_OK);
    const BIYOS_status read =
        BIYOS_getconeprmrg(from.get(), 0, n, nprm, parameter_counts.data(), parameters.data());
    ASSERT_EQ(read, BIYOS_OK);
    const BIYOS_status added = BIYOS_addcone(to.get(),
                                             n,
                                             kinds.data(),
                                             counts.data(),
                                             functions.data(),
                                             parameter_counts.data(),
                                             parameters.data(),
                                             nullptr);
    ASSERT_EQ(added, BIYOS_OK);
}

void copy_tolerances(const Model &from, const Model &to)
{
    const BIYOS_index n = count_of(from, BIYOS_getnobj);
    std::vector<BIYOS_real> absolute(at(n));
    std::vector<BIYOS_real> relative(at(n));
    ASSERT_EQ(BIYOS_getobjtolrg(from.get(), 0, n, absolute.data(), relative.data()), BIYOS_OK);
    ASSERT_EQ(BIYOS_setobjtolrg(to.get(), 0, n, absolute.data(), relative.data()), BIYOS_OK);
}

struct Known
{
    std::vector<BIYOS_index> indices;
    std::vector<BIYOS_real> values;
};

Known known_of(const std::vector<BIYOS_real> &values)
{
    Known known;
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        if (!std::isnan(values[k]))
        {
            known.indices.push_back(static_cast<BIYOS_index>(k));
            known.values.push_back(values[k]);
        }
    }
    return known;
}

void set_known(const Model &to,
               const ToleranceFamily &family,
               const Known &absolute,
               const Known &relative)
{
    BIYOS_model *model = to.get();
    const auto n_absolute = static_cast<BIYOS_index>(absolute.indices.size());
    const auto n_relative = static_cast<BIYOS_index>(relative.indices.size());
    const BIYOS_status first = family.set_listed(model,
                                                 n_absolute,
                                                 absolute.indices.data(),
                                                 absolute.values.data(),
                                                 nullptr);
    ASSERT_EQ(first, BIYOS_OK);
    const BIYOS_status second = family.set_listed(model,
                                                  n_relative,
                                                  relative.indices.data(),
                                                  nullptr,
                                                  relative.values.data());
    ASSERT_EQ(second, BIYOS_OK);
}

void copy_family(const Model &from, const Model &to, const ToleranceFamily &family)
{
    const BIYOS_index n = count_of(from, family.count);
    std::vector<BIYOS_real> absolute(at(n));
    std::vector<BIYOS_real> relative(at(n));
    ASSERT_EQ(family.get_ranged(from.get(), 0, n, absolute.data(), relative.data()), BIYOS_OK);
    set_known(to, family, known_of(absolute), known_of(relative));
}

void copy_names(const Model &from, const Model &to, const NameFamily &family)
{
    const BIYOS_index n = count_of(from, family.count);
    std::vector<const char *> names(at(n));
    ASSERT_EQ(family.get(from.get(), 0, n, names.data()), BIYOS_OK);
    std::vector<BIYOS_index> named;
    std::vector<const char *> given;
    for (BIYOS_index k = 0; k < n; ++k)
    {
        if (names[at(k)][0] != '\0')
        {
            named.push_back(k);
            given.push_back(names[at(k)]);
        }
    }
    const auto size = static_cast<BIYOS_index>(named.size());
    ASSERT_EQ(family.set(to.get(), size, named.data(), given.data()), BIYOS_OK);
}

void copy_title(const Model &from, const Model &to)
{
    const char *name = nullptr;
    ASSERT_EQ(BIYOS_getmdlname(from.get(), &name), BIYOS_OK);
    if (name[0] != '\0')
    {
        ASSERT_EQ(BIYOS_setmdlname(to.get(), name), BIYOS_OK);
    }
}

void copy_model(const Model &from, const Model &to)
{
    copy_variables(from, to);
    copy_functions(from, to);
    copy_linear(from, to);
    copy_pairs(from, to);
    copy_expressions(from, to);
    copy_constraints(from, to);
    copy_objectives(from, to);
    copy_tolerances(from, to);
    copy_special_ordered_sets(from, to);
    copy_cones(from, to);
    copy_family(from, to, kVariableTolerances);
    copy_family(from, to, kConstraintTolerances);
    copy_family(from, to, kConeTolerances);
    copy_title(from, to);
    for (const NameFamily &family : kNameFamilies)
    {
        copy_names(from, to, family);
    }
}

void build_random(const Model &model, Engine &engine)
{
    build_sample(model.get(), engine);
    const BIYOS_index functions = count_of(model, BIYOS_getnfun);
    const std::vector<BIYOS_offset> tops = add_random(model, engine, 1 + below(engine, functions));
    attach_all(model, engine, tops);
    attach_again(model, engine, tops);
    if (below(engine, 2) == 0)
    {
        const std::string name = "m" + std::to_string(below(engine, 8));
        ASSERT_EQ(BIYOS_setmdlname(model.get(), name.c_str()), BIYOS_OK);
    }
}

std::string difference(const Model &left, const Model &right)
{
    return biyos::difference(left.get()->model(), right.get()->model());
}

void expect_same(const Program &found, const Program &wanted)
{
    EXPECT_EQ(found.counts, wanted.counts);
    EXPECT_EQ(found.codes, wanted.codes);
    EXPECT_EQ(found.arguments, wanted.arguments);
    EXPECT_EQ(bits_of(found.values), bits_of(wanted.values));
}

TEST(RebuildTest, Random)
{
    for (const std::uint32_t seed : kSeeds)
    {
        SCOPED_TRACE(seed);
        const Env env;
        const Model model(env);
        const Model rebuilt(env);
        Engine engine(seed);
        build_random(model, engine);
        copy_model(model, rebuilt);
        EXPECT_EQ(difference(model, rebuilt), "");
        expect_same(read_expressions(rebuilt), read_expressions(model));
        EXPECT_EQ(env.message(), "");
    }
}

}
