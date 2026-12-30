// doorlist.cc – see doorlist.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/doorlist.h"

#include <string>
#include <vector>

#include <QFrame>
#include <QLabel>
#include <QLayoutItem>
#include <QPushButton>
#include <QSize>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "ship/native/native.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

QLabel* Words(const QString& text, const char* look) {
  auto* words = new QLabel(text);
  words->setTextFormat(Qt::PlainText);
  words->setObjectName(look);
  words->setWordWrap(true);
  words->setAttribute(Qt::WA_TransparentForMouseEvents);
  return words;
}

const char* TitleOf(ship::Door::Kind kind) {
  using Kind = ship::Door::Kind;
  switch (kind) {
    case Kind::kSetting:
      return "Change";
    case Kind::kCameras:
      return "Add and remove cameras";
    case Kind::kCommand:
      return "Ask for";
    case Kind::kEvent:
      return "Be told of";
    case Kind::kPicture:
      return "Take and give pictures";
  }
  return "";
}

// As high as what is written in it: a button asks for one line.
class DoorButton : public QPushButton {
 public:
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int width) const override {
    return layout()->heightForWidth(width);
  }
  QSize sizeHint() const override { return layout()->sizeHint(); }
  QSize minimumSizeHint() const override { return layout()->minimumSize(); }
};

QPushButton* Row(const ship::Door& door) {
  auto* row = new DoorButton;
  row->setObjectName("Door");
  row->setCursor(Qt::PointingHandCursor);
  row->setToolTip("Show it in the code");
  row->setAccessibleName(Q(door.name + ": " + door.words));
  auto* both = new QVBoxLayout(row);
  both->setContentsMargins(8, 4, 8, 5);
  both->setSpacing(0);
  both->addWidget(Words(Q(door.name), "SideTitle"));
  both->addWidget(Words(Q(door.words), door.is_open ? "Muted" : "Limit"));
  return row;
}

}  // namespace

DoorList::DoorList(QWidget* parent) : QScrollArea(parent) {
  setObjectName("Doors");
  auto* all = new QWidget;
  rows_ = new QVBoxLayout(all);
  rows_->setContentsMargins(6, 2, 6, 8);
  rows_->setSpacing(1);
  setWidget(all);
  setWidgetResizable(true);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

void DoorList::Show(const std::vector<ship::Door>& doors) {
  if (doors == doors_ && rows_->count() > 0) return;
  doors_ = doors;
  while (QLayoutItem* item = rows_->takeAt(0)) {
    if (QWidget* old = item->widget()) {
      old->hide();
      old->deleteLater();  // it may be a press on it that led here
    }
    delete item;
  }
  const auto* before = doors_.empty() ? nullptr : &doors_.front();
  for (const ship::Door& door : doors_) {
    if (&door == before || door.kind != before->kind) {
      auto* title = Words(TitleOf(door.kind), "Group");
      title->setContentsMargins(8, 8, 8, 2);
      rows_->addWidget(title);
    }
    before = &door;
    QPushButton* row = Row(door);
    connect(row, &QPushButton::clicked, this,
            [this, door] { emit Clicked(door); });
    rows_->addWidget(row);
  }
  auto* more = Words(
      doors_.empty()
          ? "It starts and stops it, and hears of its end.\n\nFor more: select "
            "an element, rest the mouse on a property and press the arrow "
            "beside its name. Your program can change it then."
          : "And every element itself: element(\"its name\").",
      "Muted");
  more->setContentsMargins(8, 8, 8, 0);
  rows_->addWidget(more);
  rows_->addStretch(1);
}

}  // namespace gps::ui
