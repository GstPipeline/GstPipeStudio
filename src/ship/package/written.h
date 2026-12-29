// written.h – ship.package's own part: what an earlier export wrote into a
// folder, and what somebody changed there since.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_PACKAGE_WRITTEN_H_
#define GPS_SHIP_PACKAGE_WRITTEN_H_

#include <map>
#include <string>

namespace gps::ship {

// The record's place in a package.
inline constexpr const char* kWritten = "gps/written.json";

class Written {
 public:
  // Reads folder; a package of 1.0.0 or 1.0.1 has no record and is known by
  // what those versions wrote.
  explicit Written(const std::string& folder);

  bool IsPackage() const { return is_package_; }
  // Whether an export wrote the file there, and its bytes are still those.
  bool Has(const std::string& file, const std::string& bytes) const;

 private:
  std::map<std::string, std::string> prints_;  // file -> its fingerprint
  bool is_package_ = false;
};

// The record of these files: place in the package -> bytes.
std::string RecordOf(const std::map<std::string, std::string>& files);

}  // namespace gps::ship

#endif  // GPS_SHIP_PACKAGE_WRITTEN_H_
