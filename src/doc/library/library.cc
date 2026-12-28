// library.cc – see library.h.
// SPDX-License-Identifier: MIT
#include "doc/library/library.h"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::doc {
namespace {

// The kept answer to key, or the engine's, kept only if no refresh happened
// while asking. Two threads may both ask the engine; the answer is the same.
template <class Answer, class Ask>
Answer Kept(std::mutex& mutex, const std::uint64_t& generation,
            std::map<std::string, Answer>& kept, const std::string& key,
            Ask ask) {
  std::uint64_t at = 0;
  {
    const std::lock_guard<std::mutex> lock(mutex);
    const auto it = kept.find(key);
    if (it != kept.end()) return it->second;
    at = generation;
  }
  Answer answer = ask();
  const std::lock_guard<std::mutex> lock(mutex);
  if (generation != at) return answer;
  return kept.emplace(key, std::move(answer)).first->second;
}

template <class Answer, class Ask>
Answer Kept(std::mutex& mutex, const std::uint64_t& generation,
            std::optional<Answer>& kept, Ask ask) {
  std::uint64_t at = 0;
  {
    const std::lock_guard<std::mutex> lock(mutex);
    if (kept) return *kept;
    at = generation;
  }
  Answer answer = ask();
  const std::lock_guard<std::mutex> lock(mutex);
  if (generation != at) return answer;
  if (!kept) kept = std::move(answer);
  return *kept;
}

}  // namespace

std::vector<std::string> Library::Missing(
    const std::vector<std::string>& factories) const {
  const std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> missing;
  for (const std::string& f : factories) {
    if (!factory_.contains(f)) missing.push_back(f);
  }
  return missing;
}

void Library::Prefetch(const std::vector<std::string>& factories) {
  for (const std::string& f : Missing(factories)) Factory(f);
}

model::VersionInfo Library::Version() {
  return Kept(mutex_, generation_, version_, [&] { return engine_.Version(); });
}

std::vector<model::FactoryEntry> Library::Factories() {
  return Kept(mutex_, generation_, factories_,
              [&] { return engine_.Factories(); });
}

std::variant<model::FactoryInfo, std::string> Library::Factory(
    const std::string& name) {
  return Kept(mutex_, generation_, factory_, name,
              [&] { return engine_.Factory(name); });
}

std::variant<std::vector<std::string>, std::string> Library::Compatible(
    const std::string& caps) {
  return Kept(mutex_, generation_, compatible_, caps,
              [&] { return engine_.Compatible(caps); });
}

std::variant<model::ParsedCaps, std::string> Library::Caps(
    const std::string& text) {
  return Kept(mutex_, generation_, caps_, text,
              [&] { return engine_.Caps(text); });
}

std::variant<std::vector<model::FactoryEntry>, std::string> Library::PluginFile(
    const std::string& path) {
  return engine_.PluginFile(path);  // a file on disk: asked each time
}

void Library::ForgetLocked() {
  ++generation_;
  version_.reset();
  factories_.reset();
  factory_.clear();
  compatible_.clear();
  caps_.clear();
}

void Library::Refresh() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    ForgetLocked();
  }
  engine_.Refresh();
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    ForgetLocked();
  }
}

engine::Report Library::Validate(const model::Plan& plan,
                                 const engine::ValidateOptions& options,
                                 const engine::CancelToken& cancel) {
  return engine_.Validate(plan, options, cancel);
}

engine::RunHandle Library::Run(const model::Plan& plan,
                               const model::ParamValues& values,
                               const engine::RunOptions& options,
                               std::shared_ptr<engine::RunObserver> observer) {
  return engine_.Run(plan, values, options, std::move(observer));
}

std::variant<model::Imported, std::string> Library::Import(
    const std::string& launch_text, std::int64_t probe_ms,
    const engine::CancelToken& cancel) {
  return engine_.Import(launch_text, probe_ms, cancel);
}

}  // namespace gps::doc
