#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/events.hpp"
#include "core/events/stream.hpp"
#include "watch.hpp"

#include <gtest/gtest.h>

#include <functional>
#include <latch>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Error;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Events;
using biyos::Field;
using biyos::find_kind;
using biyos::find_level;
using biyos::Hook;
using biyos::name_of;
using biyos::test::Peek;
using biyos::test::Watch;
using Texts = std::vector<std::string>;

constexpr int kThreads = 4;
constexpr int kRounds = 200;

std::string failure(const std::function<void()> &body)
{
    try
    {
        body();
    }
    catch (const Error &error)
    {
        return error.what();
    }
    return "no error";
}

void ignore(const Event &) {}

void describe(Event &event)
{
    event.module = "presolve";
    event.text = "removed rows";
    event.fields.push_back(Field{.name = "rows", .value = "3"});
}

void farewell(Event &event)
{
    event.text = "farewell";
}

class Farewell
{
  public:
    explicit Farewell(Env &env) : env_(env) {}
    ~Farewell() { env_.stream().emit(EventKind::Message, EventLevel::Debug, farewell); }
    Farewell(const Farewell &) = delete;
    Farewell &operator=(const Farewell &) = delete;

  private:
    Env &env_;
};

class Parting
{
  public:
    Parting(Env &env, Texts &texts) : farewell_(std::make_shared<Farewell>(env)), texts_(&texts) {}

    void operator()(const Event &event) const { texts_->push_back("p " + event.text); }

  private:
    std::shared_ptr<Farewell> farewell_;
    Texts *texts_;
};

void chatter(Env &env, std::latch &start)
{
    start.arrive_and_wait();
    for (int i = 0; i < kRounds; ++i)
    {
        env.stream().emit(EventKind::Message, EventLevel::Info, describe);
    }
}

void churn(Events &events, std::latch &start)
{
    start.arrive_and_wait();
    for (int i = 0; i < kRounds; ++i)
    {
        events.delete_hook(events.add_hook(EventKind::Message, EventLevel::Debug, ignore));
    }
}

class EventTest : public ::testing::Test
{
  protected:
    int listen(EventLevel level, Hook hook)
    {
        return events.add_hook(EventKind::Message, level, std::move(hook));
    }

    void say(EventLevel level, const std::string &text)
    {
        env.stream().emit(EventKind::Message, level, [&](Event &event) { event.text = text; });
    }

    Hook recorder(const std::string &name)
    {
        return [this, name](const Event &event) { texts.push_back(name + event.text); };
    }

    void rewire(int removed, const Event &event)
    {
        if (event.level == EventLevel::Debug)
        {
            events.delete_hook(removed);
            listen(EventLevel::Info, recorder("e "));
        }
    }

    Env env;
    Events &events = env.events();
    Texts texts;
};

}

TEST_F(EventTest, KindIds)
{
    EXPECT_EQ(find_kind(BIYOS_EVTKND_MSG), EventKind::Message);
    EXPECT_EQ(find_kind(BIYOS_EVTKND_INV), EventKind::Invariant);
    EXPECT_EQ(find_kind(BIYOS_EVTKND_SPAN), EventKind::Span);
    EXPECT_EQ(find_kind(BIYOS_EVTKND_ITER), EventKind::Iteration);
    EXPECT_EQ(find_kind(BIYOS_EVTKND_NODE), EventKind::Node);
    EXPECT_EQ(find_kind(BIYOS_EVTKND_SOL), EventKind::Solution);
    EXPECT_EQ(failure([] { find_kind(0); }), "invalid argument: event kind 0: unknown");
    EXPECT_EQ(failure([] { find_kind(7); }), "invalid argument: event kind 7: unknown");
}

TEST_F(EventTest, LevelIds)
{
    EXPECT_EQ(find_level(BIYOS_EVTLVL_DBG), EventLevel::Debug);
    EXPECT_EQ(find_level(BIYOS_EVTLVL_INFO), EventLevel::Info);
    EXPECT_EQ(find_level(BIYOS_EVTLVL_WARN), EventLevel::Warning);
    EXPECT_EQ(find_level(BIYOS_EVTLVL_ERR), EventLevel::Error);
    EXPECT_EQ(failure([] { find_level(0); }), "invalid argument: level 0: unknown");
    EXPECT_EQ(failure([] { find_level(5); }), "invalid argument: level 5: unknown");
}

TEST_F(EventTest, Names)
{
    EXPECT_EQ(name_of(EventKind::Message), "message");
    EXPECT_EQ(name_of(EventKind::Invariant), "invariant");
    EXPECT_EQ(name_of(EventKind::Span), "span");
    EXPECT_EQ(name_of(EventKind::Iteration), "iteration");
    EXPECT_EQ(name_of(EventKind::Node), "node");
    EXPECT_EQ(name_of(EventKind::Solution), "solution");
    EXPECT_EQ(name_of(EventLevel::Debug), "debug");
    EXPECT_EQ(name_of(EventLevel::Info), "info");
    EXPECT_EQ(name_of(EventLevel::Warning), "warning");
    EXPECT_EQ(name_of(EventLevel::Error), "error");
}

TEST_F(EventTest, NoRecord)
{
    int built = 0;
    const auto count = [&built](Event &) { ++built; };
    env.stream().emit(EventKind::Message, EventLevel::Error, count);
    events.delete_hook(listen(EventLevel::Debug, ignore));
    env.stream().emit(EventKind::Message, EventLevel::Error, count);
    listen(EventLevel::Error, ignore);
    env.stream().emit(EventKind::Message, EventLevel::Warning, count);
    EXPECT_EQ(built, 0);
    env.stream().emit(EventKind::Message, EventLevel::Error, count);
    EXPECT_EQ(built, 1);
}

TEST_F(EventTest, LevelFilter)
{
    listen(EventLevel::Warning, recorder(""));
    say(EventLevel::Debug, "debug");
    say(EventLevel::Info, "info");
    say(EventLevel::Warning, "warning");
    say(EventLevel::Error, "error");
    EXPECT_EQ(texts, (Texts{"warning", "error"}));
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Info));
    EXPECT_TRUE(events.wanted(EventKind::Message, EventLevel::Warning));
}

TEST_F(EventTest, KindFilter)
{
    const auto two = [](Event &event) { event.text = "two"; };
    listen(EventLevel::Debug, recorder("m "));
    events.add_hook(EventKind::Invariant, EventLevel::Error, recorder("c "));
    EXPECT_TRUE(events.wanted(EventKind::Message, EventLevel::Debug));
    EXPECT_FALSE(events.wanted(EventKind::Invariant, EventLevel::Warning));
    say(EventLevel::Error, "one");
    env.stream().emit(EventKind::Invariant, EventLevel::Error, two);
    EXPECT_EQ(texts, (Texts{"m one", "c two"}));
}

TEST_F(EventTest, LowestLevel)
{
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Error));
    const int info = listen(EventLevel::Info, ignore);
    const int error = listen(EventLevel::Error, ignore);
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Debug));
    EXPECT_TRUE(events.wanted(EventKind::Message, EventLevel::Info));
    events.delete_hook(info);
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Warning));
    EXPECT_TRUE(events.wanted(EventKind::Message, EventLevel::Error));
    events.delete_hook(error);
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Error));
}

TEST_F(EventTest, Delivering)
{
    bool inside = false;
    listen(EventLevel::Debug, [&](const Event &) { inside = events.delivering(); });
    EXPECT_FALSE(events.delivering());
    say(EventLevel::Info, "one");
    EXPECT_TRUE(inside);
    EXPECT_FALSE(events.delivering());
}

TEST_F(EventTest, Filling)
{
    bool filled = false;
    bool delivered = true;
    const auto fill = [&](Event &) { filled = events.filling(); };
    const auto fail = [](Event &) { throw std::runtime_error("fill"); };
    listen(EventLevel::Debug, [&](const Event &) { delivered = events.filling(); });
    EXPECT_FALSE(events.filling());
    env.stream().emit(EventKind::Message, EventLevel::Info, fill);
    EXPECT_TRUE(filled);
    EXPECT_FALSE(delivered);
    env.stream().emit(EventKind::Message, EventLevel::Info, fail);
    EXPECT_FALSE(events.filling());
}

TEST_F(EventTest, Order)
{
    listen(EventLevel::Debug, recorder("a "));
    const int b = listen(EventLevel::Debug, recorder("b "));
    listen(EventLevel::Debug, recorder("c "));
    say(EventLevel::Info, "one");
    events.delete_hook(b);
    listen(EventLevel::Debug, recorder("b "));
    say(EventLevel::Info, "two");
    EXPECT_EQ(texts, (Texts{"a one", "b one", "c one", "a two", "c two", "b two"}));
}

TEST_F(EventTest, Contents)
{
    std::vector<Event> kept;
    listen(EventLevel::Debug, [&kept](const Event &event) { kept.push_back(event); });
    env.stream().emit(EventKind::Message, EventLevel::Warning, describe);
    ASSERT_EQ(kept.size(), 1U);
    const Event &event = kept.front();
    EXPECT_EQ(event.kind, EventKind::Message);
    EXPECT_EQ(event.level, EventLevel::Warning);
    EXPECT_EQ(event.module, "presolve");
    EXPECT_EQ(event.text, "removed rows");
    ASSERT_EQ(event.fields.size(), 1U);
    EXPECT_EQ(event.fields.front().name, "rows");
    EXPECT_EQ(event.fields.front().value, "3");
}

TEST_F(EventTest, Ids)
{
    const int first = listen(EventLevel::Debug, ignore);
    const int second = listen(EventLevel::Debug, ignore);
    events.delete_hook(second);
    const int third = listen(EventLevel::Debug, ignore);
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 2);
    EXPECT_EQ(third, 3);
}

TEST_F(EventTest, EmptyHook)
{
    EXPECT_EQ(failure([&] { listen(EventLevel::Debug, nullptr); }),
              "invalid argument: hook: is empty");
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Error));
    EXPECT_EQ(listen(EventLevel::Debug, ignore), 1);
}

TEST_F(EventTest, UnknownId)
{
    const int id = listen(EventLevel::Debug, ignore);
    events.delete_hook(id);
    EXPECT_EQ(failure([&] { events.delete_hook(id); }), "invalid argument: hook 1: unknown");
    EXPECT_EQ(failure([&] { events.delete_hook(7); }), "invalid argument: hook 7: unknown");
}

TEST_F(EventTest, SelfRemoval)
{
    int id = 0;
    id = listen(EventLevel::Debug, [&](const Event &) { events.delete_hook(id); });
    say(EventLevel::Info, "one");
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Error));
    EXPECT_NO_THROW(say(EventLevel::Info, "two"));
}

TEST_F(EventTest, PeerRemoval)
{
    int peer = 0;
    listen(EventLevel::Debug, [&](const Event &) { events.delete_hook(peer); });
    peer = listen(EventLevel::Debug, recorder(""));
    say(EventLevel::Info, "one");
    EXPECT_TRUE(texts.empty());
    EXPECT_EQ(failure([&] { events.delete_hook(peer); }), "invalid argument: hook 2: unknown");
}

TEST_F(EventTest, NestedRemoval)
{
    const int x = listen(EventLevel::Info, recorder("x "));
    listen(EventLevel::Info, [this](const Event &) { say(EventLevel::Debug, "inner"); });
    listen(EventLevel::Info, recorder("c "));
    listen(EventLevel::Info, recorder("d "));
    listen(EventLevel::Debug, [this, x](const Event &event) { rewire(x, event); });
    say(EventLevel::Info, "outer");
    EXPECT_EQ(texts, (Texts{"x outer", "c outer", "d outer"}));
}

TEST_F(EventTest, ErasedFarewell)
{
    const int id = listen(EventLevel::Debug, Parting(env, texts));
    listen(EventLevel::Debug, recorder("r "));
    events.delete_hook(id);
    EXPECT_EQ(texts, Texts{"r farewell"});
}

TEST_F(EventTest, PrunedFarewell)
{
    const int id = listen(EventLevel::Debug, Parting(env, texts));
    listen(EventLevel::Debug, recorder("r "));
    listen(EventLevel::Info, [this, id](const Event &) { events.delete_hook(id); });
    say(EventLevel::Info, "one");
    EXPECT_EQ(texts, (Texts{"p one", "r one", "r farewell"}));
}

TEST_F(EventTest, LateHook)
{
    listen(EventLevel::Debug, [this](const Event &) { listen(EventLevel::Debug, recorder("")); });
    say(EventLevel::Info, "one");
    say(EventLevel::Info, "two");
    EXPECT_EQ(texts, Texts{"two"});
}

TEST_F(EventTest, HookThrows)
{
    const auto fail = [](const Event &) { throw std::runtime_error("hook"); };
    listen(EventLevel::Debug, fail);
    listen(EventLevel::Debug, recorder(""));
    EXPECT_NO_THROW(say(EventLevel::Info, "one"));
    EXPECT_EQ(texts, Texts{"one"});
}

TEST_F(EventTest, ThrowingFill)
{
    listen(EventLevel::Debug, recorder(""));
    const auto fill = [](Event &) { throw std::bad_alloc(); };
    EXPECT_NO_THROW(env.stream().emit(EventKind::Message, EventLevel::Info, fill));
    say(EventLevel::Info, "after");
    EXPECT_EQ(texts, Texts{"after"});
}

TEST_F(EventTest, Turns)
{
    Watch watch;
    std::latch start(kThreads);
    std::vector<std::thread> threads;
    events.add_hook(EventKind::Message, EventLevel::Info, std::ref(watch));
    for (int i = 0; i < kThreads; ++i)
    {
        threads.emplace_back(chatter, std::ref(env), std::ref(start));
    }
    for (std::thread &thread : threads)
    {
        thread.join();
    }
    EXPECT_EQ(watch.overlaps(), 0);
    EXPECT_EQ(watch.seen(), kThreads * kRounds);
}

TEST_F(EventTest, Churn)
{
    Watch watch;
    std::latch start(kThreads + 1);
    std::vector<std::thread> threads;
    events.add_hook(EventKind::Message, EventLevel::Info, std::ref(watch));
    threads.emplace_back(churn, std::ref(events), std::ref(start));
    for (int i = 0; i < kThreads; ++i)
    {
        threads.emplace_back(chatter, std::ref(env), std::ref(start));
    }
    for (std::thread &thread : threads)
    {
        thread.join();
    }
    EXPECT_EQ(watch.overlaps(), 0);
    EXPECT_EQ(watch.seen(), kThreads * kRounds);
    EXPECT_FALSE(events.wanted(EventKind::Message, EventLevel::Debug));
}

TEST_F(EventTest, OtherThread)
{
    Peek peek(events);
    listen(EventLevel::Debug, [&peek](const Event &event) { peek.hook(event); });
    env.stream().emit(EventKind::Message,
                      EventLevel::Info,
                      [&peek](Event &event) { peek.fill(event); });
    EXPECT_FALSE(peek.delivering);
    EXPECT_FALSE(peek.filling);
}
