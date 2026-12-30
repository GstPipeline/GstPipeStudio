// peekcard_test.cc – the card comes where the mouse rests on a box, goes with
// it, and covers neither the box nor what lies over the canvas.
// SPDX-License-Identifier: MIT
#include "ui/peek/peekcard.h"

#include <cstdio>
#include <string>

#include <QApplication>
#include <QPoint>
#include <QRect>
#include <QTest>
#include <QWidget>
#include <Qt>

#include "doc/peek/peek.h"
#include "model/graph/graph.h"
#include "qtui/theme/theme.h"
#include "testing/check.h"
#include "ui/canvas/canvas.h"

using gps::doc::Peek;
using gps::model::Graph;
using gps::ui::CanvasView;
using gps::ui::PeekCard;

namespace {

Peek Told(const std::string& box) {
  Peek peek;
  peek.box = box;
  peek.about = "nvinfer: Finds objects with a model";
  peek.in = {{"cam",
              "Pictures, not compressed",
              {{"1920×1080", false}, {"on the graphics card (NVMM)", false}},
              false,
              "25 pictures a second"}};
  peek.facts = {{"Works on each picture", "6.1 ms", "mostly 5 to 9 ms"}};
  for (int i = 0; i < 20; ++i) peek.course.push_back({250.0 * i, 6.0 + i % 3});
  return peek;
}

}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  QWidget stage;
  stage.resize(1100, 640);
  auto* canvas = new CanvasView(&stage);
  canvas->setGeometry(stage.rect());
  int told = 0;
  PeekCard card(
      canvas,
      [&told](const std::string& box) {
        ++told;
        return Told(box);
      },
      &stage);
  Graph graph;
  graph.Add(Graph::Element{"cam", "videotestsrc", "", {}, {}, {}});
  graph.Add(Graph::Element{"eyes", "identity", "", {}, {}, {}});
  graph.Add(Graph::Element{"show", "fakesink", "", {}, {}, {}});
  canvas->Show(graph, {}, {});
  stage.show();
  canvas->Open();
  QTest::qWait(20);
  const auto middle = [canvas](const std::string& box) {
    return canvas->BoxRect(box)->center();
  };
  const auto at = [canvas](const QPoint& point) {
    QTest::mouseMove(canvas->viewport(), point);
  };
  const QPoint nowhere(canvas->width() / 2, canvas->height() - 5);

  std::puts("-- it comes when the mouse rests, sooner while it plays");
  canvas->Flow(true);
  at(middle("eyes"));
  GPS_CHECK(!card.isVisible());
  GPS_CHECK(QTest::qWaitFor([&card] { return card.isVisible(); }, 2000));
  GPS_CHECK_EQ(card.shown().box, std::string("eyes"));

  std::puts("-- beside the box, inside the view");
  for (const std::string box : {"cam", "eyes", "show"}) {
    at(middle(box));  // the next one's follows at once
    GPS_CHECK(card.isVisible() && card.shown().box == box);
    GPS_CHECK(!card.geometry().intersects(*canvas->BoxRect(box)));
    GPS_CHECK(stage.rect().contains(card.geometry()));
  }

  std::puts("-- not over what lies over the canvas");
  constexpr int kInspector = 320;
  canvas->Cover(kInspector, 44);
  for (const std::string box : {"cam", "eyes"}) {
    at(nowhere);
    at(middle(box));
    GPS_CHECK(QTest::qWaitFor([&card] { return card.isVisible(); }, 2000));
    GPS_CHECK(card.geometry().right() <= stage.width() - kInspector);
  }
  canvas->Cover(0, 0);

  std::puts("-- new numbers: told again while it is seen, and only then");
  const int before = told;
  card.Refresh();
  GPS_CHECK_EQ(told, before + 1);
  at(nowhere);
  GPS_CHECK(!card.isVisible());
  card.Refresh();
  GPS_CHECK_EQ(told, before + 1);

  std::puts("-- a press is for the box: the card stays away until one leaves");
  at(middle("eyes"));
  GPS_CHECK(QTest::qWaitFor([&card] { return card.isVisible(); }, 2000));
  QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, middle("eyes"));
  GPS_CHECK(!card.isVisible());
  at(middle("eyes") + QPoint(3, 1));
  QTest::qWait(400);
  GPS_CHECK(!card.isVisible());
  at(nowhere);
  at(middle("eyes"));
  GPS_CHECK(QTest::qWaitFor([&card] { return card.isVisible(); }, 2000));

  std::puts("-- it can be drawn in both schemes, and lets the mouse through");
  GPS_CHECK(card.testAttribute(Qt::WA_TransparentForMouseEvents));
  GPS_CHECK(!card.grab().isNull());
  gps::qtui::Apply(gps::qtui::Scheme::kLight);
  GPS_CHECK(!card.grab().isNull());
  return gps::testing::Finish("peekcard_test");
}
