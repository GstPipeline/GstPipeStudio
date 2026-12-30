// addresses.h – where the project is on the web.
// Secret: whose account it is kept under. Files that cannot call this module
// (documents, the package's data, workflows) say the same:
// scripts/check_addresses.py compares them.
// SPDX-License-Identifier: MIT
#ifndef GPS_ADDRESSES_ADDRESSES_H_
#define GPS_ADDRESSES_ADDRESSES_H_

namespace gps::addresses {

inline constexpr const char* kRepository =
    "https://github.com/GstPipeline/GstPipeStudio";
inline constexpr const char* kSite =
    "https://gstpipeline.github.io/GstPipeStudio/";
inline constexpr const char* kSupport =
    "https://github.com/sponsors/mevlt01001";

}  // namespace gps::addresses

#endif  // GPS_ADDRESSES_ADDRESSES_H_
