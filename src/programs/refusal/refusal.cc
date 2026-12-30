// refusal.cc – see refusal.h.
// SPDX-License-Identifier: MIT
#include "programs/refusal/refusal.h"

#include <string>

#include "json/json.h"
#include "os/cli/cli.h"
#include "wire/wire.h"

namespace gps::programs {

int Usage(os::JsonOut& out, const std::string& message) {
  out.Log(message);
  out.Line(out.ForPerson() ? message : wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

int Failed(os::JsonOut& out, const std::string& message) {
  json::Writer w;
  w.BeginObject().Key("ok").Boolean(false).Key("error").String(message).End();
  out.Line(w.str());
  return 1;
}

}  // namespace gps::programs
