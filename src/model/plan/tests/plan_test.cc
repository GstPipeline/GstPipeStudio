// plan_test.cc – the structure rules of a Plan.
// SPDX-License-Identifier: MIT
#include "model/plan/plan.h"

#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include "testing/check.h"

using gps::model::Check;
using gps::model::CheckValues;
using gps::model::FlowOrder;
using gps::model::Plan;
using gps::model::With;
using gps::testing::Contains;

namespace {

Plan Chain() {
  Plan p;
  p.elements = {{"src", "videotestsrc", {{"num-buffers", "3"}}, {}},
                {"conv", "videoconvert", {}, {}},
                {"out", "fakesink", {}, {}}};
  p.links = {{{"src", "src"}, {"conv", "sink"}, "", {}},
             {{"conv", "src"}, {"out", "sink"}, "", {}}};
  p.params = {{"frames", "src", "num-buffers"}};
  return p;
}

std::string why(const Plan& p) {
  const auto e = Check(p);
  return e ? e->message : "";
}

}  // namespace

int main() {
  GPS_CHECK(!Check(Chain()));
  GPS_CHECK(Chain() == Chain());

  Plan p = Chain();
  p.elements[1].name = "a-b";
  GPS_CHECK(Contains(why(p), "bad element name"));

  p = Chain();
  p.elements[2].factory = "";
  GPS_CHECK(Contains(why(p), "no factory"));

  p = Chain();
  p.elements[2].name = "src";
  GPS_CHECK(Contains(why(p), "two elements"));

  p = Chain();
  p.links[1].sink.element = "nobody";
  GPS_CHECK(Contains(why(p), "missing element"));

  p = Chain();
  p.links.push_back({{"src", "src"}, {"out", "sink"}, "", {}});
  GPS_CHECK(Contains(why(p), "src pad src.src has two links"));

  // An Always sink pad takes one link; a Request template takes many.
  p = Chain();
  p.elements.push_back({"two", "videotestsrc", {}, {}});
  p.links.push_back({{"two", "src"}, {"out", "sink"}, "", {}});
  GPS_CHECK(Contains(why(p), "sink pad out.sink has two links"));
  p.links.back().sink = {"out", "sink_%u"};
  p.links[1].sink = {"out", "sink_%u"};
  GPS_CHECK(!Check(p));

  p = Chain();
  p.links.push_back({{"out", "src"}, {"conv", "sink_%u"}, "", {}});
  GPS_CHECK(Contains(why(p), "cycle"));

  p = Chain();
  p.params.push_back({"frames", "src", "pattern"});
  GPS_CHECK(Contains(why(p), "named twice"));
  p = Chain();
  p.params[0].element = "nobody";
  GPS_CHECK(Contains(why(p), "missing element"));

  p = Chain();
  p.elements[0].request_src["src_%u"] = -1;
  GPS_CHECK(Contains(why(p), "negative"));

  // Values: only the names are checked here.
  GPS_CHECK(!CheckValues(Chain(), {{"frames", "abc"}}));
  const auto unknown = CheckValues(Chain(), {{"nope", "1"}});
  GPS_CHECK_EQ(unknown ? unknown->message : "",
               "unknown parameter: nope. This pipeline has these: frames");
  p = Chain();
  p.params.clear();
  const auto none = CheckValues(p, {{"nope", "1"}});
  GPS_CHECK(none && Contains(none->message, "This pipeline has none"));

  // With: written where the parameter says, over the plan's own value.
  const Plan longer = With(Chain(), {{"frames", "9"}, {"nope", "1"}});
  GPS_CHECK_EQ(longer.elements[0].props.at("num-buffers"), "9");
  p = Chain();
  p.elements[0].props["num-buffers"] = "9";
  GPS_CHECK(longer == p);

  // FlowOrder: wave-by-wave preserving declaration order, including diamond
  // DAGs, unlinked elements, and long chains.
  {
    Plan diamond;
    diamond.elements = {{"sink", "fakesink", {}, {}},
                        {"b", "identity", {}, {}},
                        {"a", "identity", {}, {}},
                        {"src", "videotestsrc", {}, {}},
                        {"loose", "identity", {}, {}}};
    diamond.links = {{{"src", "src"}, {"b", "sink"}, "", {}},
                     {{"src", "src", 1}, {"a", "sink"}, "", {}},
                     {{"b", "src"}, {"sink", "sink_%u"}, "", {}},
                     {{"a", "src"}, {"sink", "sink_%u"}, "", {}}};
    GPS_CHECK(FlowOrder(diamond) ==
              std::vector<std::string>({"src", "loose", "b", "a", "sink"}));

    std::vector<std::string> before;
    for (const Plan::Element* e : gps::model::Before(diamond, "sink")) {
      before.push_back(e->name);
    }
    GPS_CHECK(before == std::vector<std::string>({"b", "a", "src"}));
    GPS_CHECK(gps::model::Before(diamond, "src").empty());
    GPS_CHECK(gps::model::Before(diamond, "sink", {"identity"}).empty());
    using Names = std::set<std::string>;
    GPS_CHECK(gps::model::Behind(diamond, {"src"}) ==
              Names({"a", "b", "sink"}));
    GPS_CHECK(gps::model::Behind(diamond, {"a", "loose"}) == Names({"sink"}));
    GPS_CHECK(gps::model::Behind(diamond, {"src"}, {"identity"}) ==
              Names({"a", "b"}));
    GPS_CHECK(gps::model::Behind(diamond, {"a"}, {"identity"}).empty());

    Plan long_chain;
    for (int i = 0; i < 256; ++i) {
      long_chain.elements.push_back(
          {"e" + std::to_string(i), "identity", {}, {}});
      if (i > 0) {
        long_chain.links.push_back({{"e" + std::to_string(i - 1), "src"},
                                    {"e" + std::to_string(i), "sink"},
                                    "",
                                    {}});
      }
    }
    const auto ordered = FlowOrder(long_chain);
    GPS_CHECK_EQ(ordered.size(), size_t(256));
    GPS_CHECK_EQ(ordered.front(), std::string("e0"));
    GPS_CHECK_EQ(ordered.back(), std::string("e255"));
  }
  return gps::testing::Finish("plan_test");
}
