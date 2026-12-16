#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/options/options.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Error;
using biyos::Evaluation;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Option;
using biyos::Revision;
using biyos::Session;
using biyos::Variable;
using biyos::VariableKind;

constexpr int kSeed = 7;

void ignore(const Event &) {}

TEST(SessionTest, Fresh)
{
    Env env;
    const Session session(env);
    EXPECT_EQ(&session.env(), &env);
    EXPECT_EQ(session.model().n_variables(), 0);
    EXPECT_TRUE(session.settings().empty());
    EXPECT_FALSE(session.evaluating());
}

TEST(SessionTest, CopyModel)
{
    Env env;
    Session source(env);
    const Variable variable{.kind = VariableKind::Continuous, .lower = 1.0, .upper = 2.0};
    source.change().add_variables(std::span(&variable, 1));
    const Session copy(env, source);
    EXPECT_EQ(copy.model().n_variables(), 1);
}

TEST(SessionTest, CopySettings)
{
    Env env;
    Session source(env);
    source.settings().set_int(Option::Seed, kSeed, env.stream());
    const Session copy(env, source);
    EXPECT_EQ(copy.lookup().get_int(Option::Seed), kSeed);
}

TEST(SessionTest, CopyHooks)
{
    Env env;
    Session source(env);
    source.add_hook(EventKind::Message, EventLevel::Debug, ignore);
    const Session copy(env, source);
    EXPECT_TRUE(source.stream().wanted(EventKind::Message, EventLevel::Debug));
    EXPECT_FALSE(copy.stream().wanted(EventKind::Message, EventLevel::Debug));
}

TEST(SessionTest, CopyRevision)
{
    Env env;
    Session source(env);
    source.change();
    const Session copy(env, source);
    EXPECT_NE(copy.revision().serial, source.revision().serial);
    EXPECT_EQ(copy.revision().edits, 0U);
}

TEST(SessionTest, Serial)
{
    Env env;
    std::uint64_t freed = 0;
    {
        const Session session(env);
        freed = session.revision().serial;
    }
    const Session session(env);
    EXPECT_NE(session.revision().serial, freed);
}

TEST(SessionTest, Edits)
{
    Env env;
    Session session(env);
    EXPECT_EQ(session.revision().edits, 0U);
    session.change();
    session.change();
    EXPECT_EQ(session.revision().edits, 2U);
    session.evaluation();
    EXPECT_EQ(session.revision().edits, 2U);
    session.settings().set_int(Option::Seed, kSeed, env.stream());
    EXPECT_EQ(session.revision().edits, 3U);
    const int id = session.add_hook(EventKind::Message, EventLevel::Debug, ignore);
    session.delete_hook(id);
    EXPECT_EQ(session.revision().edits, 5U);
}

TEST(SessionTest, Check)
{
    Env env;
    Session session(env);
    const Session other(env);
    const Revision origin = session.revision();
    EXPECT_NO_THROW(session.check(origin));
    EXPECT_THROW(session.check(other.revision()), Error);
    session.change();
    EXPECT_THROW(session.check(origin), Error);
}

TEST(SessionTest, Kept)
{
    Env env;
    Session session(env);
    const Evaluation &built = session.evaluation();
    EXPECT_EQ(session.cached(), &built);
}

TEST(SessionTest, Dropped)
{
    Env env;
    Session session(env);
    session.evaluation();
    session.change();
    EXPECT_EQ(session.cached(), nullptr);
}

TEST(SessionTest, Evaluated)
{
    Env env;
    Session session(env);
    std::vector<const Session *> seen;
    const auto keep = [&seen](const Event &event) { seen.push_back(event.model); };
    session.add_hook(EventKind::Span, EventLevel::Debug, keep);
    session.evaluation();
    EXPECT_EQ(seen, (std::vector<const Session *>{&session, &session}));
}

TEST(SessionTest, CopyEvaluation)
{
    Env env;
    Session source(env);
    source.evaluation();
    const Session copy(env, source);
    EXPECT_EQ(copy.cached(), nullptr);
}

TEST(SessionTest, OtherEnv)
{
    Env env;
    Env other;
    const Session source(env);
    const Session copy(other, source);
    EXPECT_EQ(&copy.env(), &other);
    EXPECT_EQ(env.handles(), 1);
    EXPECT_EQ(other.handles(), 1);
}

}
