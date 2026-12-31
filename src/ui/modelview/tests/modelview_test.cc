// modelview_test.cc – ui.modelview: what is asked and what is not, how long it
// takes, and the rows of pictures one of which is chosen.
// SPDX-License-Identifier: MIT
#include "ui/modelview/modelview.h"

#include <cstdio>
#include <string>
#include <vector>

#include <QApplication>
#include <QColor>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QString>
#include <QToolButton>
#include <QWidget>

#include "detector/fitting/fitting.h"
#include "os/files/files.h"
#include "qtui/theme/tests/shoot.h"
#include "qtui/theme/theme.h"
#include "testing/check.h"

using gps::detector::Fitted;
using gps::detector::Request;
using gps::testing::Contains;
using gps::ui::ModelView;

namespace {

// All that is read on it now.
std::string Read(const QWidget& on) {
  std::string all;
  for (const QLabel* l : on.findChildren<QLabel*>()) {
    if (l->isVisible()) all += l->text().toStdString() + "\n";
  }
  for (const QRadioButton* r : on.findChildren<QRadioButton*>()) {
    if (r->isVisible()) all += r->text().toStdString() + "\n";
  }
  return all;
}

void Press(const QWidget& on, const char* name) {
  auto* button = on.findChild<QPushButton*>(name);
  GPS_CHECK(button != nullptr && button->isVisible());
  if (button != nullptr) button->click();
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  const gps::os::TempFolder folder("gps-modelview");

  std::puts("-- the file says all: only the video is asked for");
  auto* view =
      new ModelView("/x/helmet.onnx", {{640, 480}, {"helmet", "vest", "cone"}},
                    "rtsp://door", nullptr);
  std::vector<Request> tried;
  QObject::connect(view, &ModelView::TryWanted,
                   [&tried](const Request& r) { tried.push_back(r); });
  std::vector<int> chosen;
  QObject::connect(view, &ModelView::Chosen,
                   [&chosen](int way) { chosen.push_back(way); });
  view->show();
  GPS_CHECK(Contains(Read(*view), "helmet.onnx") &&
            Contains(Read(*view),
                     "It looks at pictures of 640 × 480 and "
                     "finds helmet, vest, cone."));
  GPS_CHECK(view->findChild<QPlainTextEdit*>() == nullptr);
  GPS_CHECK(view->findChildren<QSpinBox*>().isEmpty());
  gps::testing::Shoot(*view, "model-asks");
  Press(*view, "Try");
  GPS_CHECK(tried.size() == 1 && tried[0].onnx == "/x/helmet.onnx" &&
            tried[0].video == "rtsp://door" && tried[0].names.empty() &&
            tried[0].picture.width == 0);
  view->Tell("DeepStream makes the model ready");
  GPS_CHECK(Contains(Read(*view), "DeepStream makes the model ready") &&
            Contains(Read(*view), "0:00"));
  gps::testing::Shoot(*view, "model-works");

  std::puts("-- it did not work: why, over the same questions");
  view->ShowWhy("TensorRT cannot run a step of this model");
  GPS_CHECK(Contains(Read(*view), "TensorRT cannot run a step"));
  GPS_CHECK_EQ(view->findChild<QLineEdit*>()->text().toStdString(),
               "rtsp://door");

  std::puts("-- one row for each way, the surest taken until another one is");
  const std::string picture = folder.path() + "/found.png";
  QImage image(320, 180, QImage::Format_RGB32);
  image.fill(QColor(90, 120, 90));
  GPS_CHECK(image.save(QString::fromStdString(picture)));
  Fitted fitted;
  fitted.reads = "8400 boxes in output0";
  fitted.pictures_seen = 30;
  fitted.preparation = 2;
  fitted.ways = {{0, 1, {{"helmet", 3}}, {picture, picture, picture}, ""},
                 {1, 0, {}, {}, ""},  // it found nothing: no row
                 {2, 9, {{"helmet", 41}, {"vest", 7}}, {picture, picture}, ""}};
  view->Show(fitted);
  GPS_CHECK(Contains(Read(*view), "Which row has its boxes") &&
            Contains(Read(*view), "3 × helmet in 30 pictures") &&
            Contains(Read(*view), "41 × helmet, 7 × vest in 30 pictures"));
  gps::testing::Shoot(*view, "model-found");
  Press(*view, "Use");
  GPS_CHECK(chosen.size() == 1 && chosen[0] == 2);
  for (auto* r : view->findChildren<QRadioButton*>()) {
    if (!r->isVisible() || r->isChecked()) continue;
    r->click();
    break;
  }
  Press(*view, "Use");
  GPS_CHECK_EQ(chosen.back(), 0);

  std::puts("-- a picture is looked at larger; what is sure has one row");
  std::vector<std::string> looked;
  QObject::connect(
      view, &ModelView::PictureWanted,
      [&looked](const std::string& file) { looked.push_back(file); });
  fitted.ways.erase(fitted.ways.begin(), fitted.ways.begin() + 2);
  view->Show(fitted);
  GPS_CHECK(Contains(Read(*view), "Are the boxes in the right places?"));
  const QList<QToolButton*> pictures = view->findChildren<QToolButton*>();
  GPS_CHECK_EQ(pictures.size(), 2);
  if (!pictures.isEmpty()) pictures.front()->click();
  GPS_CHECK(looked.size() == 1 && looked[0] == picture);
  fitted.ways[0].found.clear();
  view->Show(fitted);
  GPS_CHECK(Contains(Read(*view), "It found nothing in 30 pictures"));
  view->close();

  std::puts("-- the file says nothing: its classes and its size are asked for");
  ModelView open("/x/a.onnx", {}, "", nullptr);
  open.setAttribute(Qt::WA_DeleteOnClose, false);
  QObject::connect(&open, &ModelView::TryWanted,
                   [&tried](const Request& r) { tried.push_back(r); });
  open.show();
  gps::testing::Shoot(open, "model-asks-all");
  open.findChild<QPlainTextEdit*>()->setPlainText(" helmet \n\nvest\n");
  const auto sides = open.findChildren<QSpinBox*>();
  GPS_CHECK_EQ(sides.size(), 2);
  if (sides.size() == 2) sides[1]->setValue(384);
  Press(open, "Try");
  const std::vector<std::string> names{"helmet", "vest"};
  GPS_CHECK(tried.back().names == names && tried.back().picture.width == 640 &&
            tried.back().picture.height == 384 && tried.back().video.empty());

  ModelView published("/x/yolox_s.onnx", {{640, 640}, {}}, "", nullptr);
  published.setAttribute(Qt::WA_DeleteOnClose, false);
  QObject::connect(&published, &ModelView::TryWanted,
                   [&tried](const Request& r) { tried.push_back(r); });
  published.show();
  Press(published, "Coco");
  gps::testing::Shoot(published, "model-of-coco");
  Press(published, "Try");
  GPS_CHECK(tried.back().names.size() == 80 && tried.back().names[5] == "bus" &&
            tried.back().names[79] == "toothbrush");
  return gps::testing::Finish("modelview_test");
}
