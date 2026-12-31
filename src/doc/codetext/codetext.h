// codetext.h – the pipeline that a program's code holds as a string.
// Secret: how Python, C and C++ write a string (quotes, escapes, raw strings,
// strings side by side or added up, comments between them) and name their
// files, and what tells such a string from a quoted value inside a pipeline.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_CODETEXT_CODETEXT_H_
#define GPS_DOC_CODETEXT_CODETEXT_H_

#include <string>
#include <string_view>

namespace gps::doc {

// The string that is given to parse_launch, or else the one with the most
// links, as the program has it when it runs; "" when the code holds none. A
// value that the program puts in stands there as it is written:
// "location={path}".
std::string PipelineInCode(std::string_view code);

// Whether a file of this name is code that can hold one.
bool IsCode(const std::string& path);

}  // namespace gps::doc

#endif  // GPS_DOC_CODETEXT_CODETEXT_H_
