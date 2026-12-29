// target_test.cc – the words that name what is played, and wrong ones.
// SPDX-License-Identifier: MIT
#include "programs/target/target.h"

#include <string>
#include <variant>
#include <vector>

#include "testing/check.h"

using gps::programs::Target;
using gps::programs::TargetOf;
using gps::programs::Values;

namespace {

std::string Wrong(const std::vector<std::string>& args,
                  Values values = Values::kNone) {
  const auto read = TargetOf(args, values, "usage");
  const auto* why = std::get_if<std::string>(&read);
  return why ? *why : "";
}

}  // namespace

int main() {
  const auto plain = TargetOf({"a.conf"}, Values::kNone, "usage");
  if (const auto* t = std::get_if<Target>(&plain)) {
    GPS_CHECK(t->path == "a.conf" && !t->played && t->only.empty() &&
              !t->timeout_ms && t->values.empty());
  }
  GPS_CHECK(std::holds_alternative<Target>(plain));
  const auto all = TargetOf({"rate=5", "--only", "a,b", "--timeout-ms", "200",
                             "a.conf", "--only", "c", "text=x=y"},
                            Values::kTaken, "usage");
  if (const auto* t = std::get_if<Target>(&all)) {
    GPS_CHECK(t->path == "a.conf" && t->timeout_ms == 200 &&
              t->only == std::vector<std::string>({"a,b", "c"}));
    GPS_CHECK(t->values.at("rate") == "5" && t->values.at("text") == "x=y");
  }
  GPS_CHECK(std::holds_alternative<Target>(all));
  const auto named = TargetOf({"a=b.conf", "--played"}, Values::kNone, "usage");
  GPS_CHECK(std::holds_alternative<Target>(named) &&
            std::get<Target>(named).path == "a=b.conf" &&
            std::get<Target>(named).played);

  GPS_CHECK_EQ(Wrong({}), std::string("usage"));
  GPS_CHECK_EQ(Wrong({"a.conf", "b.conf"}), std::string("usage"));
  GPS_CHECK_EQ(Wrong({"a.conf", "--what"}), std::string("usage"));
  GPS_CHECK_EQ(Wrong({"a.conf", "--what=1"}, Values::kTaken),
               std::string("usage"));
  GPS_CHECK_EQ(Wrong({"a.conf", "x=1"}), std::string("usage"));
  GPS_CHECK_EQ(Wrong({"a.conf", "--played", "--only", "a"}),
               std::string("usage"));
  GPS_CHECK_EQ(Wrong({"a.conf", "--only"}),
               std::string("--only needs element names"));
  GPS_CHECK_EQ(Wrong({"a.conf", "--timeout-ms"}),
               std::string("--timeout-ms needs a number of milliseconds"));
  GPS_CHECK(!Wrong({"a.conf", "--timeout-ms", "soon"}).empty());
  return gps::testing::Finish("target_test");
}
