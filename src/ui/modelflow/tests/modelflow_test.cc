// modelflow_test.cc – ui.modelflow: from a file to the settings nvinfer gets,
// with a trying of the test's own.
// SPDX-License-Identifier: MIT
#include "ui/modelflow/modelflow.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QTest>
#include <QWidget>

#include "detector/fitting/fitting.h"
#include "detector/onnx/tests/written.h"
#include "os/files/files.h"
#include "qtui/background/background.h"
#include "qtui/prompt/tests/silent.h"
#include "testing/check.h"
#include "ui/modelview/modelview.h"

using gps::detector::Fitted;
using gps::detector::Request;
using gps::testing::Contains;
using gps::ui::ModelFlow;
using namespace gps::detector::testing;  // NOLINT(google-build-using-namespace)

namespace {

struct Answers : gps::testing::Silent {
  std::vector<std::string> files;
  std::vector<std::string> AskFiles(const std::string& /*title*/,
                                    const std::string& /*at*/,
                                    bool /*several*/) override {
    return files;
  }
};

std::string Read(const QWidget& on) {
  std::string all;
  for (const QLabel* l : on.findChildren<QLabel*>()) {
    if (l->isVisible()) all += l->text().toStdString() + "\n";
  }
  return all;
}

void Press(const QWidget& on, const char* name) {
  auto* button = on.findChild<QPushButton*>(name);
  GPS_CHECK(button != nullptr);
  if (button != nullptr) button->click();
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  const gps::os::TempFolder folder("gps-modelflow");
  const std::string onnx = folder.path() + "/helmet.onnx";
  GPS_CHECK(!gps::os::WriteFileAtomic(
      onnx, Bytes(7, Slot(11, "images", 1, {1, 3, 640, 640}) +
                         Slot(12, "out", 1, {1, 5, 84})) +
                Note("names", "{0: 'helmet'}")));
  const std::string settings = folder.path() + "/helmet.txt";

  Answers prompt;
  std::vector<ModelFlow::Use> used;
  std::atomic<bool> hold{false};
  std::atomic<int> stopped{0};
  std::string why;
  const auto fit = [&](const Request& request,
                       const std::function<void(const std::string&)>& say,
                       const std::function<bool()>& stop)
      -> std::variant<Fitted, std::string> {
    say("Trying " + gps::os::NameOf(request.onnx));
    while (hold && !stop()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (stop()) {
      ++stopped;
      return "Stopped.";
    }
    if (!why.empty()) return why;
    Fitted fitted;
    fitted.settings = settings;
    fitted.reads = "84 boxes";
    fitted.pictures_seen = 30;
    fitted.ways = {{0, 9, {{"helmet", 41}}, {}, "red first"}};
    return fitted;
  };
  gps::qtui::Background background;
  {
    ModelFlow flow(fit, prompt, background, nullptr,
                   [&used](const ModelFlow::Use& u) { used.push_back(u); });

    std::puts("-- a file that is none, or no file");
    flow.Begin(settings, "", "");
    GPS_CHECK(prompt.errors.size() == 1 && flow.View() == nullptr);
    flow.Begin("", "", "");  // the dialog is cancelled
    GPS_CHECK(prompt.errors.size() == 1 && flow.View() == nullptr);

    std::puts("-- tried, looked at, used");
    prompt.files = {onnx};
    flow.Begin("", "detector", "rtsp://door");
    GPS_CHECK(flow.View() != nullptr && flow.View()->isVisible());
    hold = true;
    Press(*flow.View(), "Try");
    GPS_CHECK(QTest::qWaitFor(
        [&] { return Contains(Read(*flow.View()), "Trying helmet.onnx"); }));
    hold = false;
    GPS_CHECK(QTest::qWaitFor(
        [&] { return Contains(Read(*flow.View()), "84 boxes"); }));
    Press(*flow.View(), "Use");
    GPS_CHECK(used.size() == 1 && used[0].box == "detector" &&
              used[0].settings == settings && used[0].video == "rtsp://door");
    GPS_CHECK_EQ(gps::os::ReadFile(settings).value_or(""),
                 std::string("red first"));
    GPS_CHECK(QTest::qWaitFor([&] { return flow.View() == nullptr; }));

    std::puts(
        "-- it does not work: why is on the window, and it is asked again");
    why = "TensorRT cannot run a step of this model";
    flow.Begin(onnx, "", "");
    Press(*flow.View(), "Try");
    GPS_CHECK(QTest::qWaitFor(
        [&] { return Contains(Read(*flow.View()), "TensorRT cannot"); }));

    std::puts("-- stopped, and closed while it works: nothing is said of it");
    hold = true;
    Press(*flow.View(), "Try");
    QTest::qWait(30);
    for (auto* b : flow.View()->findChildren<QPushButton*>()) {
      if (b->text() == "Stop") b->click();
    }
    GPS_CHECK(QTest::qWaitFor([&] { return stopped == 1; }));
    GPS_CHECK(QTest::qWaitFor(
        [&] { return Contains(Read(*flow.View()), "TRY IT ON"); }));
    GPS_CHECK(!Contains(Read(*flow.View()), "Stopped"));
    Press(*flow.View(), "Try");
    QTest::qWait(30);
    flow.View()->close();
    GPS_CHECK(QTest::qWaitFor([&] { return stopped == 2; }));
    flow.Begin(onnx, "", "");
    Press(*flow.View(), "Try");
    QTest::qWait(30);
  }  // the document goes while a model is tried
  GPS_CHECK(QTest::qWaitFor([&] { return stopped == 3; }));
  GPS_CHECK(QTest::qWaitFor([&] { return background.running() == 0; }));
  GPS_CHECK(used.size() == 1 && prompt.errors.size() == 1);
  return gps::testing::Finish("modelflow_test");
}
