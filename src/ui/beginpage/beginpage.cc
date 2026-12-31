// beginpage.cc – see beginpage.h.
// SPDX-License-Identifier: MIT
#include "ui/beginpage/beginpage.h"

#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "qtui/theme/theme.h"

namespace gps::ui {
namespace {

constexpr int kWidth = 440;
constexpr double kTitle = 13;  // points

}  // namespace

BeginPage::BeginPage(QWidget* parent) : QWidget(parent) {
  setObjectName("Begin");
  setFixedWidth(kWidth);
  auto* title = new QLabel("An empty pipeline");
  QFont font = qtui::UiFont(kTitle);
  font.setBold(true);
  title->setFont(font);
  auto* how = new QLabel(
      "Every pipeline begins with a source, changes what the source gives "
      "from element to element, and ends in a sink that shows or saves it.\n\n"
      "Double-click an element in the list on the left and go on with the + "
      "beside it. Or drop a video, a model, a pipeline or your Python or C++ "
      "file here, or paste code or a gst\u2011launch command: Ctrl+V.");
  how->setObjectName("Hint");
  how->setWordWrap(true);
  for (QLabel* l : {title, how}) l->setAlignment(Qt::AlignCenter);

  const auto button = [](const char* name, const char* text, const char* tip) {
    auto* b = new QToolButton;
    b->setObjectName(name);
    b->setText(text);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    return b;
  };
  street_ = button("Primary", "Find people and cars in a video",
                   "DeepStream's own detector and its video of a street, to go "
                   "on from: another camera, another model, your program");
  street_->hide();
  picture_ = button("Primary", "Start with a test picture",
                    "A moving picture and a window that shows it, to go on "
                    "from");
  auto* open = button("Second", "Open a pipeline…", "A .conf file");
  auto* example = button("LinkButton", "Look at an example…",
                         "Pipelines that work, each with a few words on it");
  auto* model = button("LinkButton", "Try your own model…",
                       "An .onnx that finds things in pictures, on a video of "
                       "yours, with NVIDIA DeepStream");
  auto* own = button("LinkButton", "Make an element of your own…",
                     "Your code in the pipeline: a small script, or C++");
  connect(street_, &QToolButton::clicked, this,
          [this] { emit StreetWanted(); });
  connect(picture_, &QToolButton::clicked, this,
          [this] { emit TestPictureWanted(); });
  connect(open, &QToolButton::clicked, this, [this] { emit OpenWanted(); });
  connect(example, &QToolButton::clicked, this,
          [this] { emit ExampleWanted(); });
  connect(model, &QToolButton::clicked, this, [this] { emit ModelWanted(); });
  connect(own, &QToolButton::clicked, this, [this] { emit OwnWanted(); });

  auto* ways = new QHBoxLayout;
  ways->setSpacing(8);
  ways->addStretch(1);
  ways->addWidget(picture_);
  ways->addWidget(open);
  ways->addStretch(1);
  // One under the other: three in a row are cut in a narrow window.
  auto* more = new QVBoxLayout;
  more->setSpacing(2);
  for (QToolButton* link : {example, model, own}) {
    more->addWidget(link, 0, Qt::AlignHCenter);
  }
  auto* layout = new QVBoxLayout(this);
  layout->setSpacing(8);
  layout->addWidget(title);
  layout->addWidget(how);
  layout->addSpacing(8);
  layout->addWidget(street_, 0, Qt::AlignHCenter);
  layout->addLayout(ways);
  layout->addLayout(more);
}

void BeginPage::OfferStreet() {
  street_->show();
  picture_->setObjectName("Second");
}

}  // namespace gps::ui
