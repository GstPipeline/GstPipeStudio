// debugger_test.cc – a run that is looked at: held, moved back by one picture,
// compared with the line; and a window that goes while it plays.
// SPDX-License-Identifier: MIT
#include "ui/debugger/debugger.h"

#include <cstdio>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QSlider>
#include <QString>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include "doc/planning/planning.h"
#include "engine/api/api.h"
#include "engine/supervisor/supervisor.h"
#include "model/plan/plan.h"
#include "qtui/theme/tests/shoot.h"
#include "qtui/theme/theme.h"
#include "testing/check.h"

namespace {
using gps::model::Plan;
QPushButton* Button(QWidget* dialog, const QString& text) {
  for (auto* b : dialog->findChildren<QPushButton*>()) {
    if (b->text() == text) return b;
  }
  return nullptr;
}
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  gps::engine::SupervisorEngine engine(
      {QApplication::applicationDirPath().toStdString() + "/gps-engine-worker",
       {}});
  Plan plan;
  std::vector<std::string> names;
  if (argc > 1) {
    const auto real = gps::doc::PlanOfFile(argv[1], {});
    if (const auto* error = std::get_if<std::string>(&real)) {
      std::printf("%s\n", error->c_str());
      return 1;
    }
    plan = std::get<Plan>(real);
    for (int i = 2; i < argc; ++i) names.emplace_back(argv[i]);
  } else {
    plan.elements = {{"source",
                      "videotestsrc",
                      {{"is-live", "true"}, {"pattern", "ball"}},
                      {}},
                     {"color", "videobalance", {{"saturation", "0"}}, {}},
                     {"end", "fakesink", {}, {}}};
    plan.links = {{{"source", "src", -1},
                   {"color", "sink"},
                   "video/x-raw,width=320,height=240",
                   {}},
                  {{"color", "src", -1}, {"end", "sink"}, "", {}}};
    names = {"source.src", "color.src"};
  }
  const auto report = engine.Validate(plan, {}, gps::engine::CancelToken());
  if (report.status != gps::engine::Report::Status::kOk) {
    std::printf("Validation failed: %s\n", report.message.c_str());
    return 1;
  }
  QWidget window;
  bool started = false, seen = false;
  QTimer timer;
  int ticks = 0;
  QObject::connect(&timer, &QTimer::timeout, [&] {
    auto* dialog = window.findChild<QDialog*>("VisualDebugger");
    if (!dialog) return;
    if (++ticks > (argc > 1 ? 1800 : 150)) {
      for (const auto* l : dialog->findChildren<QLabel*>()) {
        std::printf("%s\n", l->text().toUtf8().constData());
      }
      timer.stop();
      dialog->reject();
      return;
    }
    auto* start = Button(dialog, "Start inspection");
    if (!started && start && start->isEnabled()) {
      for (std::size_t i = 0; i < names.size(); ++i) {
        GPS_CHECK(
            dialog->findChild<QComboBox*>("InspectPad" + QString::number(i))
                ->currentText()
                .toStdString() == names[i]);
      }
      started = true;
      start->click();
      return;
    }
    auto* seek = dialog->findChild<QSlider*>();
    auto* freeze = Button(dialog, "Freeze");
    if (!started || !seek || seek->maximum() < 6 || !freeze ||
        !freeze->isEnabled()) {
      return;
    }
    auto* pair = dialog->findChild<QComboBox*>();
    if (names.size() > 2) {
      bool ready = false;
      for (auto* label : dialog->findChildren<QLabel*>()) {
        if (label->text().startsWith("The same frame.")) ready = true;
      }
      if (!ready || seek->value() < 1) return;
    }
    timer.stop();
    freeze->click();
    const int at = seek->value();
    Button(dialog, "Previous")->click();
    GPS_CHECK(seek->value() == at - 1);
    Button(dialog, "Next")->click();
    GPS_CHECK(seek->value() == at);
    for (auto* label : dialog->findChildren<QLabel*>()) {
      std::printf("%s\n", label->text().toUtf8().constData());
    }
    gps::testing::Shoot(*dialog, "inspect");
    gps::qtui::Apply(gps::qtui::Scheme::kLight);
    gps::testing::Shoot(*dialog, "inspect-light");
    if (names.size() > 2) {
      const auto stages = dialog->findChildren<QToolButton*>("Choice");
      stages[0]->click();
      stages[1]->click();
      GPS_CHECK(pair->currentIndex() == 1);
      gps::testing::Shoot(*dialog, "aligned");
    }
    for (auto* option : dialog->findChildren<QCheckBox*>()) {
      if (option->text() == "Wipe") {
        GPS_CHECK(option->isEnabled());
        option->click();
        gps::testing::Shoot(*dialog, "wipe");
        if (names.size() == 4) {
          pair->setCurrentIndex(pair->count() - 1);
          GPS_CHECK(option->isEnabled());
          gps::testing::Shoot(*dialog, "masks");
        }
      }
    }
    seen = true;
    dialog->reject();
  });
  timer.start(100);
  gps::ui::ShowDebugger(&window, engine, plan, report.pads, names);
  const auto gone = [&] { return !window.findChild<QDialog*>(); };
  GPS_CHECK(QTest::qWaitFor(gone, argc > 1 ? 200'000 : 20'000));
  GPS_CHECK(started && seen);

  // It is asked for twice while it plays: the same one. Its owner goes: it
  // does not wait for the pipeline's own end.
  if (argc == 1) {
    auto owner = std::make_unique<QWidget>();
    gps::ui::ShowDebugger(owner.get(), engine, plan, report.pads, names);
    auto* first = owner->findChild<QDialog*>();
    auto* start = Button(first, "Start inspection");
    GPS_CHECK(QTest::qWaitFor([&] { return start->isEnabled(); }, 10'000));
    start->click();
    GPS_CHECK(QTest::qWaitFor(
        [&] {
          return !Button(first, "Freeze") ||
                 Button(first, "Freeze")->isEnabled();
        },
        10'000));
    gps::ui::ShowDebugger(owner.get(), engine, plan, report.pads, names);
    GPS_CHECK(owner->findChildren<QDialog*>() == QList<QDialog*>{first});
    owner.reset();
  }
  return gps::testing::Finish("debugger_test");
}
