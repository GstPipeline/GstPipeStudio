// refusal.h – what a program answers when it does not do what it was asked.
// Secret: the shape of that answer for a person and for a program, and the exit
// codes that go with it: 2 for words it cannot use, 1 for what did not work.
// SPDX-License-Identifier: MIT
#ifndef GPS_PROGRAMS_REFUSAL_REFUSAL_H_
#define GPS_PROGRAMS_REFUSAL_REFUSAL_H_

#include <string>

#include "os/cli/cli.h"

namespace gps::programs {

// The words were wrong. Returns 2.
int Usage(os::JsonOut& out, const std::string& message);
// It was understood and did not work: {"ok":false,"error":..}. Returns 1.
int Failed(os::JsonOut& out, const std::string& message);

}  // namespace gps::programs

#endif  // GPS_PROGRAMS_REFUSAL_REFUSAL_H_
