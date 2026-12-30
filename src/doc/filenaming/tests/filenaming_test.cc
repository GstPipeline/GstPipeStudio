// filenaming_test.cc – how a chosen file is written in a setting, where the
// next one is looked for, and where one lies that is named without its folder.
// SPDX-License-Identifier: MIT
#include "doc/filenaming/filenaming.h"

#include <cstdio>
#include <optional>
#include <string>

#include "model/filesetting/filesetting.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
namespace os = gps::os;
using model::FileUse;

namespace {

void HowOneIsNamed(const std::string& folder) {
  std::puts("-- a chosen file, written as its setting wants it");
  const std::string beside = folder + "/models/x.txt";
  GPS_CHECK_EQ(doc::NameFiles(FileUse::kRead, {beside}, "old.txt", folder),
               "models/x.txt");
  GPS_CHECK_EQ(doc::NameFiles(FileUse::kRead, {beside}, "", ""), beside);
  GPS_CHECK_EQ(doc::NameFiles(FileUse::kRead, {"/m/x.txt"}, "", folder),
               "/m/x.txt");
  // One that is written lies where it was said, wherever it is played.
  GPS_CHECK_EQ(doc::NameFiles(FileUse::kWritten, {beside}, "", folder), beside);
  GPS_CHECK_EQ(
      doc::NameFiles(FileUse::kAddress, {"/v/a b.mp4"}, "rtsp://x", folder),
      "file:///v/a%20b.mp4");
  GPS_CHECK_EQ(doc::NameFiles(FileUse::kAddresses, {"/v/a.mp4", "/v/b,c.mp4"},
                              "rtsp://door", folder),
               "rtsp://door,file:///v/a.mp4,file:///v/b%2Cc.mp4");
}

void WhereToLook(const std::string& folder) {
  std::puts("-- the next one is looked for where the last one is");
  const std::string file = folder + "/a b.mp4";
  GPS_CHECK_EQ(doc::LookFrom(FileUse::kRead, "a b.mp4", folder), file);
  GPS_CHECK_EQ(doc::LookFrom(FileUse::kRead, file, ""), file);
  GPS_CHECK_EQ(doc::LookFrom(FileUse::kRead, "gone.mp4", folder), folder);
  GPS_CHECK_EQ(doc::LookFrom(FileUse::kRead, "", ""), "");
  GPS_CHECK_EQ(doc::LookFrom(FileUse::kAddresses,
                             "rtsp://door," + os::FileUriOf(file), folder),
               file);
  GPS_CHECK_EQ(doc::LookFrom(FileUse::kAddress, "rtsp://door", folder), folder);
}

void WhereOneLies(const std::string& folder) {
  std::puts("-- one named without its folder is the document's own");
  model::Plan plan;
  plan.elements = {{"src", "filesrc", {}, {}}, {"end", "filesink", {}, {}}};
  plan.links = {{{"src", "src"}, {"end", "sink"}, "", {}}};
  const auto of = [&](const char* element, const std::string& value) {
    return doc::FileBeside(plan, element, "location", value, folder);
  };
  GPS_CHECK(of("src", "a b.mp4") == folder + "/a b.mp4");
  GPS_CHECK(of("src", "gone.mp4") == std::nullopt);
  GPS_CHECK(of("src", "/etc/hosts") == std::nullopt);
  GPS_CHECK(of("end", "a b.mp4") == std::nullopt);  // it is written
}

}  // namespace

int main() {
  const os::TempFolder temp("gps_filenaming_test");
  const std::string folder = temp.path();
  GPS_CHECK(!os::WriteFileAtomic(folder + "/a b.mp4", "x"));
  HowOneIsNamed(folder);
  WhereToLook(folder);
  WhereOneLies(folder);
  return gps::testing::Finish("filenaming_test");
}
