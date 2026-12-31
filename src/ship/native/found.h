// found.h – ship.native's own part, not its face: the text with which a class
// hears what its models found.
// Secret: how it is read off a picture in each language: with DeepStream's own
// headers in C++; in Python, which has none, by the places its fields lie in
// (measured with the headers of 6.4, 9.0 and 9.2), told apart by the size
// DeepStream itself says one of them has.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_NATIVE_FOUND_H_
#define GPS_SHIP_NATIVE_FOUND_H_

#include <string>
#include <vector>

namespace gps::ship {

// Where it is heard, and the name of the member that hears it.
struct Finding {
  std::vector<std::string> elements;
  std::string name;
};

struct FoundText {
  std::string before;  // the class
  std::string member;  // the one it is asked with
  std::string
      reader;  // C++: among the private members; Python: after the class
  std::string on_picture;  // where one the program reads is made
};
FoundText FoundInPython(const Finding& finding);
FoundText FoundInCpp(const Finding& finding, const std::string& class_name);
// What a CMakeLists.txt says for it, about this program.
std::string FoundInCMake(const std::string& program);

}  // namespace gps::ship

#endif  // GPS_SHIP_NATIVE_FOUND_H_
