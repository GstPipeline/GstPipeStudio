// peek.cc – see peek.h.
// SPDX-License-Identifier: MIT
#include "doc/peek/peek.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "doc/pace/pace.h"
#include "doc/trend/trend.h"
#include "model/capswords/capswords.h"

namespace gps::doc {
namespace {

constexpr std::size_t kNamed = 3;     // boxes at the other end
constexpr std::size_t kSides = 3;     // kinds of things in, or out
constexpr std::size_t kEnough = 8;    // samples to say "mostly" of
constexpr double kAlike = 0.1;        // of a rate: the same
constexpr double kAllItsTime = 0.95;  // it can do no more

// One pad, before those alike are told as one.
struct Pad {
  std::string with;
  std::string caps;
  double rate = -1;
  double bytes = -1;
};

std::string Joined(const std::vector<std::string>& names) {
  std::string text;
  const std::size_t shown = names.size() <= kNamed ? names.size() : kNamed - 1;
  for (std::size_t i = 0; i < shown; ++i) {
    const bool last = i + 1 == names.size();
    text += (i == 0 ? "" : last ? " and " : ", ") + names[i];
  }
  if (shown == names.size()) return text;
  return text + " and " + std::to_string(names.size() - shown) + " more";
}

std::string Bits(double bytes) {
  constexpr double kKilo = 1000;
  constexpr double kMega = kKilo * kKilo;
  const double bits = bytes * 8;
  return bits >= kMega   ? Number(bits / kMega) + " Mbit/s"
         : bits >= kKilo ? Number(bits / kKilo) + " kbit/s"
                         : Number(bits) + " bit/s";
}

bool HasPlace(const model::CapsWords& words) {
  return std::ranges::any_of(words.traits,
                             [](const auto& t) { return t.first == "place"; });
}

std::string RateOf(const Pad& pad, const model::CapsWords& words, bool each) {
  if (pad.rate < 0 || words.kind.empty()) return "";
  const double whole = pad.rate < 10 ? pad.rate : std::round(pad.rate);
  std::string text = Number(whole) + " " + words.piece;
  if (Number(whole) != "1") {
    text = Number(whole) + " " +
           (words.piece == "piece of sound" ? "pieces of sound"
            : words.piece == "batch"        ? "batches"
                                            : words.piece + "s");
  }
  text += " a second";
  // How large a picture is that is not compressed, everyone can work out, and
  // of one on the card the number is not even that.
  if (!HasPlace(words) && pad.bytes > 0) text += ", " + Bits(pad.bytes);
  return each ? text + " each" : text;
}

bool Alike(const Pad& a, const Pad& b) {
  return a.caps == b.caps &&
         std::abs(a.rate - b.rate) <= std::max(1.0, kAlike * a.rate);
}

using Words = std::vector<model::CapsWords>;

Words WordsOf(const std::vector<Pad>& pads) {
  Words words;
  for (const Pad& pad : pads) {
    if (!pad.caps.empty()) words.push_back(model::WordsOf(pad.caps));
  }
  return words;
}

// Marks what of went was something else when it came in, and adds the names of
// that to changed, each once.
void Compare(const Words& came, const model::CapsWords& went, Side& side,
             std::vector<std::string>& changed) {
  const auto note = [&changed](const std::string& name) {
    if (std::ranges::find(changed, name) == changed.end()) {
      changed.push_back(name);
    }
  };
  // "Pictures" of "Pictures, not compressed": sound is no other picture.
  const auto sort = [](const model::CapsWords& words) {
    return words.kind.substr(0, words.kind.find(','));
  };
  Words alike;
  std::ranges::copy_if(came, std::back_inserter(alike),
                       [&](const auto& c) { return sort(c) == sort(went); });
  if (alike.empty()) return;
  side.same = std::ranges::any_of(alike, [&went](const auto& c) {
    return c.kind == went.kind && c.traits == went.traits;
  });
  if (side.same) return;
  if (std::ranges::none_of(
          alike, [&went](const auto& c) { return c.kind == went.kind; })) {
    note("compression");
  }
  for (std::size_t i = 0; i < went.traits.size(); ++i) {
    const auto& [name, value] = went.traits[i];
    bool there = false;
    bool as_now = false;
    for (const model::CapsWords& c : alike) {
      for (const auto& [other, was] : c.traits) {
        there = there || other == name;
        as_now = as_now || (other == name && was == value);
      }
    }
    if (!there || as_now) continue;
    side.traits[i].changed = true;
    note(name);
  }
}

// came: what the box was given; {}: these are what it is given.
std::vector<Side> SidesOf(const std::vector<Pad>& pads, const Words& came,
                          std::vector<std::string>& changed) {
  std::vector<Side> sides;
  std::vector<bool> told(pads.size(), false);
  std::vector<std::string> others;
  for (std::size_t i = 0; i < pads.size(); ++i) {
    if (told[i]) continue;
    std::vector<std::string> with;
    std::size_t alike = 0;
    for (std::size_t j = i; j < pads.size(); ++j) {
      if (told[j] || !Alike(pads[i], pads[j])) continue;
      told[j] = true;
      ++alike;
      if (!pads[j].with.empty()) with.push_back(pads[j].with);
    }
    if (sides.size() == kSides) {
      others.insert(others.end(), with.begin(), with.end());
      continue;
    }
    const model::CapsWords words = model::WordsOf(pads[i].caps);
    Side& side = sides.emplace_back();
    side.with = Joined(with);
    side.kind = words.kind;
    for (const auto& [name, value] : words.traits) {
      side.traits.push_back({value, false});
    }
    side.rate = RateOf(pads[i], words, alike > 1);
    Compare(came, words, side, changed);
  }
  if (!others.empty()) {
    sides.push_back({Joined(others), "Something else each", {}, false, ""});
  }
  return sides;
}

void Changes(const std::vector<std::string>& changed, Peek& peek) {
  std::string names;
  for (const std::string& name : changed) {
    names += (names.empty() ? "" : ", ") + name;
  }
  if (!names.empty()) peek.facts.push_back({"Changes", names, ""});
}

std::string Mostly(const std::vector<Trend::Timed>& course) {
  std::vector<double> known;
  for (const Trend::Timed& at : course) {
    if (at.value >= 0) known.push_back(at.value);
  }
  if (known.size() < kEnough) return "";
  std::ranges::sort(known);
  const std::size_t tenth = known.size() / 10;
  const std::string low = Number(known[tenth]);
  const std::string high = Number(known[known.size() - 1 - tenth]);
  if (low == high) return "";
  return "mostly " + low + " to " + high + " ms";
}

}  // namespace

Peek PeekOf(const std::string& box, const Trend& trend,
            const std::map<std::string, std::string>& owners) {
  const auto box_of = [&owners](const std::string& element) {
    const auto owner = owners.find(element);
    return owner == owners.end() ? element : owner->second;
  };
  Peek peek;
  peek.box = box;
  std::vector<Pad> in, out;
  std::vector<std::string> elements;
  for (const Row& row : trend.rows()) {
    if (box_of(row.element) != box) continue;
    elements.push_back(row.element);
    for (const Flow& flow : trend.Flows(row.element)) {
      const std::string with = flow.other.empty() ? "" : box_of(flow.other);
      if (with == box || (with.empty() && flow.caps.empty())) continue;
      (flow.out ? out : in).push_back({with, flow.caps, flow.rate, flow.bytes});
    }
  }
  if (elements.empty()) return peek;
  std::vector<std::string> changed;
  peek.in = SidesOf(in, {}, changed);
  peek.out = SidesOf(out, WordsOf(in), changed);

  const std::string piece = [&] {
    for (const auto* pads : {&in, &out}) {
      for (const Pad& pad : *pads) {
        if (!pad.caps.empty()) return model::WordsOf(pad.caps).piece;
      }
    }
    return std::string("picture");
  }();
  const std::string element = Telling(trend, elements);
  const std::string who = elements.size() > 1 ? element + ": " : "";
  const auto lately = [&](Metric metric) {
    return trend.Lately(element, metric);
  };
  const auto time = [&](Metric metric, const std::string& name) {
    if (lately(metric) < 0) return false;
    peek.course = trend.Series(element, metric);
    peek.facts.push_back(
        {who + name, Said(metric, lately(metric)), Mostly(peek.course)});
    return true;
  };
  const Pace pace = PacesOf(trend, owners).at(box);
  const bool aside = std::ranges::any_of(trend.rows(), [&](const Row& row) {
    return row.element == element && row.aside;
  });
  if (time(Metric::kWaiting, "Keeps each " + piece)) {
    if (const double held = lately(Metric::kQueue); held > 0) {
      peek.facts.push_back(
          {who + "Holds now", Said(Metric::kQueue, held), "of playing time"});
    }
  } else if (aside && pace.share < kAllItsTime) {
    if (time(Metric::kProcessing, "Has each " + piece + " for")) {
      std::string& more = peek.facts.back().more;
      more += (more.empty() ? "" : ". ") +
              std::string("On a thread of its own: it may also wait then");
    }
  } else if (time(Metric::kProcessing, "Works on each " + piece) &&
             pace.share >= 0) {
    const std::string next = "of the time until the next one comes";
    const double percent = std::round(pace.share * 100);
    peek.facts.push_back(
        {who + "Busy", percent < 1 ? "less than 1 %" : Number(percent) + " %",
         pace.share < kAllItsTime
             ? next
             : next + ": it works, or waits for what comes after it"});
  }
  if (!pace.found.empty()) {
    peek.facts.push_back({"Finds now", pace.found, ""});
  }
  Changes(changed, peek);
  if (lately(Metric::kAge) > 0 && !out.empty()) {
    peek.facts.push_back({"Behind the source",
                          Said(Metric::kAge, lately(Metric::kAge)),
                          "when it leaves here"});
  }
  if (lately(Metric::kLost) > 0) {
    peek.facts.push_back({who + "Throws away",
                          Number(lately(Metric::kLost)) + " a second",
                          "it is full: what comes after it is too slow"});
  }
  if (lately(Metric::kDrop) > 0) {
    peek.facts.push_back({who + "Drops",
                          Said(Metric::kDrop, lately(Metric::kDrop)),
                          "of them: they came too late"});
  }
  return peek;
}

Peek PeekOf(const std::string& box, const std::vector<Carried>& links) {
  Peek peek;
  peek.box = box;
  std::vector<Pad> in, out;
  for (const Carried& link : links) {
    if (link.from == box) out.push_back({link.to, link.caps, -1, -1});
    if (link.to == box) in.push_back({link.from, link.caps, -1, -1});
  }
  std::vector<std::string> changed;
  peek.in = SidesOf(in, {}, changed);
  peek.out = SidesOf(out, WordsOf(in), changed);
  Changes(changed, peek);
  const bool known = std::ranges::any_of(
      links, [](const Carried& link) { return !link.caps.empty(); });
  peek.hint = known ? "Press Run to see how long it takes."
                    : "Press Check to see what flows through it.";
  return peek;
}

}  // namespace gps::doc
