// explain.h – what sets a running pipeline's pace, in a plain sentence.
// Secret: which measured numbers mean which trouble, how sure they must be
// before anything is said, and what helps against it. The numbers themselves
// are engine.metrics's.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_EXPLAIN_EXPLAIN_H_
#define GPS_ENGINE_EXPLAIN_EXPLAIN_H_

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::engine {

// One edit of the pipeline that should help.
struct QueueAfter {
  model::SrcPadKey pad;  // the queue goes between it and what it leads to
  bool operator==(const QueueAfter&) const = default;
};
struct SetProperty {
  std::string element;
  std::string property;
  std::string value;
  bool operator==(const SetProperty&) const = default;
};
using Remedy = std::variant<std::monostate, QueueAfter, SetProperty>;

struct Explanation {
  enum class Kind {
    kFine,     // it keeps up
    kPace,     // nothing is lost; this is why it does not go faster
    kTrouble,  // pictures are lost, come late or do not come
  };
  Kind kind = Kind::kFine;
  std::string element;  // the one it is about; empty: none more than another
  std::string what;     // what happens, one or two sentences
  std::string help;     // what to do about it; empty: nothing
  Remedy remedy;        // the same as an edit, when one edit does it
  std::string mark{};   // what is said on its box: "slowest", "camera gone"
  bool operator==(const Explanation&) const = default;
};

// A source that went silent for at least the silence threshold during the run.
struct Incident {
  std::string element;
  double from_ms = 0;
  double duration_ms = 0;
  bool recovered = false;
  std::string what;
  bool operator==(const Incident&) const = default;
};

// Hears the samples of one run; it looks at the last few seconds.
class Explainer {
 public:
  explicit Explainer(model::Plan plan);
  void Add(const MetricsSample& sample);
  // nullopt: too early to say. The first of AllNow().
  std::optional<Explanation> Now() const;
  // Every independent active finding, busiest first; empty when too early.
  std::vector<Explanation> AllNow() const;
  // Every live source silence episode seen across the whole run.
  std::vector<Incident> Incidents() const;
  // What one who only waits has not been told yet: a network camera gives
  // nothing any more, or it is back.
  std::vector<std::string> News();

 private:
  // One that should give pictures all the time, in the run's time.
  struct Giver {
    double last_ms = -1;          // when it gave one, or was first waited for
    double silent_since_ms = -1;  // negative: it is not silent
    bool gave = false;            // ever
  };
  struct Seen {  // of one element since the run began
    double first_in_ms = -1;
    Giver out;
  };
  struct Camera {  // on the network, in one of DeepStream's sources
    std::string element;
    std::int64_t number = 0;  // there
    std::string address;
    Giver giver;
  };
  void Hear(Giver& giver, bool gave, const std::string& element,
            const std::string& who);
  void HearCameras(const MetricsSample& sample);
  bool HoldsCameras(const std::string& element) const;
  std::optional<Explanation> GoneCameras() const;

  model::Plan plan_;
  std::vector<Camera> cameras_;
  std::vector<std::string> news_;
  double begin_ms_ = 0;  // where the first kept sample began
  double moved_ms_ = 0;  // when something last went through any element
  double last_sample_ms_ = 0;
  bool live_seen_ = false;
  std::deque<MetricsSample> kept_;
  std::map<std::string, Seen> seen_;
  std::vector<Incident> incidents_;
};

}  // namespace gps::engine

#endif  // GPS_ENGINE_EXPLAIN_EXPLAIN_H_
