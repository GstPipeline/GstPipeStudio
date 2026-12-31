// modelview.cc – see modelview.h.
// SPDX-License-Identifier: MIT
#include "ui/modelview/modelview.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <QAbstractButton>
#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLatin1Char>
#include <QLineEdit>
#include <QObject>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSize>
#include <QSpinBox>
#include <QStackedWidget>
#include <QString>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "detector/coco/coco.h"
#include "detector/fitting/fitting.h"
#include "detector/nvinfer/nvinfer.h"
#include "os/files/files.h"
#include "qtui/words/words.h"

namespace gps::ui {
namespace {

using qtui::Q;
using qtui::Title;
using qtui::Words;

constexpr int kNarrow = 620, kWidth = 780;
constexpr int kAround = 220, kRow = 190, kRows = 3;  // of the pictures
constexpr QSize kPicture(228, 128);
constexpr std::size_t kNamed = 8;  // classes, by name
constexpr int kUsual = 640;        // most models' pictures

enum Page { kQuestions, kAtWork, kFound };

QLabel* Head(const std::string& onnx) {
  auto* head = new QLabel(Q(os::NameOf(onnx)));
  head->setObjectName("InspectorTitle");
  head->setTextFormat(Qt::PlainText);
  return head;
}

QLabel* Quiet(const QString& text) {
  QLabel* words = Words(text);
  words->setObjectName("Muted");
  return words;
}

// What the file says; what it leaves open is asked for below.
std::string Says(const detector::Told& told) {
  std::string says;
  if (told.picture.width > 0) {
    says = "It looks at pictures of " + std::to_string(told.picture.width) +
           " × " + std::to_string(told.picture.height);
  }
  if (!told.names.empty()) {
    says += says.empty() ? "It finds " : " and finds ";
    const std::size_t named = std::min(told.names.size(), kNamed);
    for (std::size_t i = 0; i < named; ++i) {
      says += (i == 0 ? "" : ", ") + told.names[i];
    }
    if (told.names.size() > named) {
      says += " and " + std::to_string(told.names.size() - named) + " more";
    }
  }
  return says.empty() ? "" : says + ".";
}

QHBoxLayout* Buttons(const std::vector<QPushButton*>& buttons) {
  auto* row = new QHBoxLayout;
  row->addStretch(1);
  for (QPushButton* button : buttons) row->addWidget(button);
  return row;
}

}  // namespace

ModelView::ModelView(const std::string& onnx, const detector::Told& told,
                     const std::string& video, QWidget* parent)
    : QDialog(parent), onnx_(onnx), pages_(new QStackedWidget) {
  setWindowTitle("Use your own model");
  setAttribute(Qt::WA_DeleteOnClose);
  pages_->addWidget(Questions(told));
  pages_->addWidget(AtWork());
  pages_->addWidget(Found());
  auto* all = new QVBoxLayout(this);
  all->addWidget(pages_);
  resize(kNarrow, sizeHint().height());
  ShowVideo(video);
  second_.setInterval(1000);
  connect(&second_, &QTimer::timeout, this, &ModelView::Since);
}

QWidget* ModelView::Questions(const detector::Told& told) {
  auto* page = new QWidget;
  auto* all = new QVBoxLayout(page);
  all->setSpacing(8);
  all->addWidget(Head(onnx_));
  if (const std::string says = Says(told); !says.empty()) {
    all->addWidget(Words(Q(says)));
  }
  if (told.names.empty()) {
    all->addSpacing(8);
    all->addWidget(Title("WHAT IT FINDS"));
    all->addWidget(
        Quiet("The file does not say it. One name in a line, in the order the "
              "model was trained with."));
    names_ = new QPlainTextEdit;
    names_->setObjectName("Field");
    names_->setPlaceholderText("helmet\nvest");
    names_->setTabChangesFocus(true);
    names_->setMaximumHeight(110);
    all->addWidget(names_);
    auto* published = new QHBoxLayout;
    auto* coco = new QPushButton("Fill in COCO's 80");
    coco->setObjectName("Coco");
    coco->setAutoDefault(false);
    coco->setToolTip("person, bicycle, car and 77 more, in their usual order");
    connect(coco, &QPushButton::clicked, this, [this] {
      QStringList names;
      for (const std::string& name : detector::CocoNames()) names << Q(name);
      names_->setPlainText(names.join('\n'));
    });
    published->addWidget(coco);
    published->addWidget(
        Quiet("Most models that were published ready to use find these."), 1);
    all->addLayout(published);
  }
  if (told.picture.width <= 0 || told.picture.height <= 0) {
    all->addSpacing(8);
    all->addWidget(Title("ITS PICTURE"));
    all->addWidget(
        Quiet("The file leaves the size open. Give the one the model was "
              "trained with."));
    auto* size = new QHBoxLayout;
    const auto side = [size] {
      auto* box = new QSpinBox;
      box->setRange(32, 4096);
      box->setSingleStep(32);
      box->setValue(kUsual);
      size->addWidget(box);
      return box;
    };
    width_ = side();
    size->addWidget(new QLabel("×"));
    height_ = side();
    size->addStretch(1);
    all->addLayout(size);
  }
  all->addSpacing(8);
  all->addWidget(Title("TRY IT ON"));
  auto* row = new QHBoxLayout;
  video_ = new QLineEdit;
  video_->setPlaceholderText("A street that comes with DeepStream");
  auto* choose = new QPushButton("Choose…");
  choose->setAutoDefault(false);
  connect(choose, &QPushButton::clicked, this, &ModelView::VideoWanted);
  row->addWidget(video_, 1);
  row->addWidget(choose);
  all->addLayout(row);
  all->addWidget(
      Quiet("A video in which there is something to find, or a camera's "
            "address."));
  why_ = Words("");
  why_->setObjectName("FormError");
  why_->hide();
  all->addSpacing(8);
  all->addWidget(why_);
  all->addStretch(1);
  auto* cancel = new QPushButton("Cancel");
  cancel->setAutoDefault(false);
  auto* attempt = new QPushButton("Try it");
  attempt->setObjectName("Try");
  attempt->setDefault(true);
  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  connect(attempt, &QPushButton::clicked, this, &ModelView::Try);
  all->addLayout(Buttons({cancel, attempt}));
  return page;
}

QWidget* ModelView::AtWork() {
  auto* page = new QWidget;
  auto* all = new QVBoxLayout(page);
  all->setSpacing(10);
  all->addWidget(Head(onnx_));
  all->addStretch(1);
  doing_ = Words("");
  all->addWidget(doing_);
  auto* moves = new QProgressBar;
  moves->setRange(0, 0);
  moves->setTextVisible(false);
  moves->setMaximumHeight(6);
  all->addWidget(moves);
  since_ = Quiet("");
  all->addWidget(since_);
  all->addStretch(2);
  auto* stop = new QPushButton("Stop");
  connect(stop, &QPushButton::clicked, this, &ModelView::StopWanted);
  all->addLayout(Buttons({stop}));
  return page;
}

QWidget* ModelView::Found() {
  auto* page = new QWidget;
  auto* all = new QVBoxLayout(page);
  all->setSpacing(8);
  all->addWidget(Head(onnx_));
  reads_ = Quiet("");
  all->addWidget(reads_);
  question_ = Words("");
  all->addWidget(question_);
  auto* inside = new QWidget;
  rows_ = new QVBoxLayout(inside);
  rows_->setContentsMargins(0, 0, 0, 0);
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setWidget(inside);
  all->addWidget(scroll, 1);
  ways_ = new QButtonGroup(this);
  auto* again = new QPushButton("Another video…");
  again->setAutoDefault(false);
  connect(again, &QPushButton::clicked, this,
          [this] { pages_->setCurrentIndex(kQuestions); });
  use_ = new QPushButton("Use it");
  use_->setObjectName("Use");
  connect(use_, &QPushButton::clicked, this,
          [this] { emit Chosen(ways_->checkedId()); });
  all->addLayout(Buttons({again, use_}));
  return page;
}

void ModelView::ShowVideo(const std::string& address) {
  video_->setText(Q(address));
}

void ModelView::Try() {
  detector::Request request{onnx_};
  request.video = video_->text().trimmed().toStdString();
  if (names_ != nullptr) {
    for (const QString& line :
         names_->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
      if (const QString name = line.trimmed(); !name.isEmpty()) {
        request.names.push_back(name.toStdString());
      }
    }
  }
  if (width_ != nullptr) request.picture = {width_->value(), height_->value()};
  doing_->clear();
  began_.start();
  Since();
  second_.start();
  pages_->setCurrentIndex(kAtWork);
  emit TryWanted(request);
}

void ModelView::Since() {
  const qint64 seconds = began_.elapsed() / 1000;
  since_->setText(QString("%1:%2")
                      .arg(seconds / 60)
                      .arg(seconds % 60, 2, 10, QLatin1Char('0')));
}

void ModelView::Tell(const std::string& words) { doing_->setText(Q(words)); }

void ModelView::ShowWhy(const std::string& why) {
  second_.stop();
  why_->setText(Q(why));
  why_->setVisible(!why.empty());
  pages_->setCurrentIndex(kQuestions);
}

void ModelView::Show(const detector::Fitted& fitted) {
  second_.stop();
  while (QLayoutItem* old = rows_->takeAt(0)) {
    delete old->widget();
    delete old;
  }
  const bool several = fitted.ways.size() > 1;
  const bool nothing = std::ranges::all_of(
      fitted.ways, [](const detector::Way& way) { return way.found.empty(); });
  reads_->setText(Q("It gives " + fitted.reads + "."));
  question_->setText(Q(
      nothing ? "It found nothing in " + std::to_string(fitted.pictures_seen) +
                    " pictures. Is there anything for it in this video?"
      : several
          ? "Which row has its boxes in the right places? The file does not "
            "say how the model wants its pictures, so each row tried "
            "another way."
          : "Are the boxes in the right places?"));
  std::vector<detector::Way> ways = fitted.ways;
  std::ranges::stable_sort(ways, std::ranges::greater{},
                           [&fitted](const detector::Way& way) {
                             return way.preparation == fitted.preparation;
                           });
  int rows = 0;
  for (const detector::Way& way : ways) {
    if (way.found.empty() && way.preparation != fitted.preparation) continue;
    ++rows;
    auto* row = new QFrame;
    auto* lines = new QVBoxLayout(row);
    auto* radio =
        new QRadioButton(Q(detector::InWords(way.found) + " in " +
                           std::to_string(fitted.pictures_seen) + " pictures"));
    radio->setToolTip(Q("Pictures prepared as " +
                        detector::Preparations()
                            .at(static_cast<std::size_t>(way.preparation))
                            .words));
    radio->setChecked(way.preparation == fitted.preparation);
    ways_->addButton(radio, way.preparation);
    lines->addWidget(radio);
    auto* pictures = new QHBoxLayout;
    for (const std::string& file : way.pictures) {
      auto* picture = new QToolButton;
      picture->setAutoRaise(true);
      picture->setIcon(QIcon(QPixmap(Q(file)).scaled(
          kPicture * devicePixelRatio(), Qt::KeepAspectRatio,
          Qt::SmoothTransformation)));
      picture->setIconSize(kPicture);
      picture->setToolTip("Look at it larger");
      picture->setCursor(Qt::PointingHandCursor);
      connect(picture, &QToolButton::clicked, this,
              [this, file] { emit PictureWanted(file); });
      pictures->addWidget(picture);
    }
    pictures->addStretch(1);
    lines->addLayout(pictures);
    rows_->addWidget(row);
  }
  rows_->addStretch(1);
  use_->setText(nothing ? "Use it as it is" : "Use it");
  use_->setDefault(true);
  pages_->setCurrentIndex(kFound);
  resize(std::max(width(), kWidth),
         std::max(height(), kAround + kRow * std::min(rows, kRows)));
}

}  // namespace gps::ui
