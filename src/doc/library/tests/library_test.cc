// library_test.cc – a factory is asked once; Prefetch brings what is missing;
// Refresh forgets; running is passed through.
// SPDX-License-Identifier: MIT
#include "doc/library/library.h"

#include <condition_variable>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

// Counts the catalog questions that reach the engine.
struct Counting : gps::testing::FakeEngine {
  int factory = 0;
  int factories = 0;
  int refreshed = 0;
  std::function<void(const std::string&)> on_factory;
  std::function<void()> on_refresh;
  std::variant<gps::model::FactoryInfo, std::string> Factory(
      const std::string& name) override {
    ++factory;
    auto answer = FakeEngine::Factory(name);
    if (on_factory) on_factory(name);
    return answer;
  }
  std::vector<gps::model::FactoryEntry> Factories() override {
    ++factories;
    return FakeEngine::Factories();
  }
  void Refresh() override {
    ++refreshed;
    if (on_refresh) on_refresh();
  }
};

}  // namespace

int main() {
  Counting engine;
  engine.Knows("videotestsrc", "<src");
  engine.Knows("fakesink", "sink");
  gps::doc::Library library(engine);

  std::puts("-- a factory is asked once, a missing one too");
  GPS_CHECK(std::holds_alternative<gps::model::FactoryInfo>(
      library.Factory("videotestsrc")));
  library.Factory("videotestsrc");
  GPS_CHECK_EQ(engine.factory, 1);
  GPS_CHECK(std::holds_alternative<std::string>(library.Factory("none")));
  library.Factory("none");
  GPS_CHECK_EQ(engine.factory, 2);
  GPS_CHECK_EQ(library.Factories().size(), 2U);
  library.Factories();
  GPS_CHECK_EQ(engine.factories, 1);

  std::puts("-- Prefetch asks only what is missing");
  GPS_CHECK(library.Missing({"videotestsrc", "fakesink"}) ==
            std::vector<std::string>{"fakesink"});
  library.Prefetch({"videotestsrc", "fakesink"});
  GPS_CHECK_EQ(engine.factory, 3);
  GPS_CHECK(library.Missing({"videotestsrc", "fakesink"}).empty());
  library.Factory("fakesink");
  GPS_CHECK_EQ(engine.factory, 3);

  std::puts("-- Refresh forgets, and the engine refreshes");
  engine.Knows("none", "sink");  // installed since
  library.Refresh();
  GPS_CHECK_EQ(engine.refreshed, 1);
  GPS_CHECK(
      std::holds_alternative<gps::model::FactoryInfo>(library.Factory("none")));
  GPS_CHECK_EQ(engine.factory, 4);

  std::puts("-- an answer started before Refresh never overwrites the new one");
  {
    std::mutex gate;
    std::condition_variable cv;
    bool entered = false;
    bool release = false;
    engine.on_factory = [&](const std::string& name) {
      if (name != "late") return;
      std::unique_lock<std::mutex> lock(gate);
      entered = true;
      cv.notify_all();
      cv.wait(lock, [&] { return release; });
    };
    std::variant<gps::model::FactoryInfo, std::string> first;
    std::thread slow([&] { first = library.Factory("late"); });
    {
      std::unique_lock<std::mutex> lock(gate);
      cv.wait(lock, [&] { return entered; });
    }
    engine.on_factory = {};
    engine.Knows("late", "sink");
    library.Refresh();
    {
      std::lock_guard<std::mutex> lock(gate);
      release = true;
    }
    cv.notify_all();
    slow.join();
    GPS_CHECK(std::holds_alternative<std::string>(first));
    GPS_CHECK(std::holds_alternative<gps::model::FactoryInfo>(
        library.Factory("late")));
  }

  std::puts("-- an answer started during engine.Refresh is not kept either");
  {
    std::mutex gate;
    std::condition_variable cv;
    bool in_refresh = false;
    bool query_done = false;
    engine.on_refresh = [&] {
      std::unique_lock<std::mutex> lock(gate);
      in_refresh = true;
      cv.notify_all();
      cv.wait(lock, [&] { return query_done; });
      engine.Knows("mid", "sink");
    };
    std::thread refresher([&] { library.Refresh(); });
    {
      std::unique_lock<std::mutex> lock(gate);
      cv.wait(lock, [&] { return in_refresh; });
    }
    const auto stale = library.Factory("mid");
    GPS_CHECK(std::holds_alternative<std::string>(stale));
    {
      std::lock_guard<std::mutex> lock(gate);
      query_done = true;
    }
    cv.notify_all();
    refresher.join();
    engine.on_refresh = {};
    GPS_CHECK(std::holds_alternative<gps::model::FactoryInfo>(
        library.Factory("mid")));
  }

  std::puts("-- running is passed through");
  int validated = 0;
  engine.on_validate = [&](const gps::model::Plan&,
                           const gps::engine::CancelToken&) {
    ++validated;
    return gps::engine::Report{};
  };
  library.Validate({}, {}, gps::engine::CancelToken{});
  library.Validate({}, {}, gps::engine::CancelToken{});
  GPS_CHECK_EQ(validated, 2);
  GPS_CHECK(std::get<std::string>(
                library.Import("x", 0, gps::engine::CancelToken{})) == "fake");
  return gps::testing::Finish("library_test");
}
