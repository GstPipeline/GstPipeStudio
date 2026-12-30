// field.cc – see field.h.
// SPDX-License-Identifier: MIT
#include "ui/inspector/field.h"

#include <algorithm>
#include <optional>
#include <string>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QEnterEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QString>
#include <QStringList>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "model/catalog/catalog.h"
#include "model/change/change.h"
#include "model/filesetting/filesetting.h"
#include "qtui/theme/icons.h"
#include "qtui/words/words.h"

namespace gps::ui {
namespace {

using qtui::Q;

// A line that shows the whole of a value it has no room for, on a hover.
class ValueLine : public QLineEdit {
 protected:
  bool event(QEvent* event) override {
    if (event->type() == QEvent::ToolTip) {
      constexpr int kSides = 24;
      const bool cut =
          fontMetrics().horizontalAdvance(text()) > width() - kSides;
      setToolTip(cut ? text() : "");
    }
    return QLineEdit::event(event);
  }
};

// The wheel goes through the properties: it changes none on its way.
class ValueList : public QComboBox {
 protected:
  void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};

void Mark(QWidget& editor, bool changed) {  // the style sheet's
  editor.setProperty("changed", changed);
  editor.style()->unpolish(&editor);
  editor.style()->polish(&editor);
}

// When it takes a new value, in one word; nothing when the element does not
// tell.
void AddTag(QHBoxLayout& top, model::Change change) {
  const char* word = change == model::Change::kWhilePlaying  ? "live"
                     : change == model::Change::kWhilePaused ? "paused only"
                     : change == model::Change::kBeforeStart ? "restart"
                                                             : nullptr;
  if (word == nullptr) return;
  auto* tag = new QLabel(word);
  tag->setObjectName("Tag");
  tag->setProperty("tone",
                   change == model::Change::kWhilePlaying ? "live" : "");
  tag->setToolTip(Q(model::Say(change)));
  top.addWidget(tag);
}

const char* ChooseWhat(model::FileUse use) {  // nullptr: it names no file
  switch (use) {
    case model::FileUse::kNone:
    case model::FileUse::kElsewhere:
      break;
    case model::FileUse::kRead:
    case model::FileUse::kAddress:
      return "Choose a file";
    case model::FileUse::kAddresses:
      return "Add files";
    case model::FileUse::kWritten:
      return "Choose where to write it";
    case model::FileUse::kFolder:
      return "Choose a folder";
  }
  return nullptr;
}

}  // namespace

Field::Field(const model::PropertyInfo& property, bool outside)
    : name_(property.name),
      text_(Q(property.name + " " + property.blurb)),
      default_(property.default_value),
      reset_(new QToolButton) {
  auto* all = new QVBoxLayout(this);
  all->setContentsMargins(0, 0, 0, 0);
  all->setSpacing(4);
  auto* top = new QHBoxLayout;
  top->setSpacing(2);
  editor_ = Editor(property);
  editor_->setObjectName(Q(name_));
  setFocusProxy(editor_);
  const bool is_switch = property.kind == "boolean";  // it says its name
  if (is_switch) {
    top->addWidget(editor_, 1);
  } else {
    auto* label = new QLabel(Q(name_));
    label->setMinimumWidth(0);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    label->setToolTip(Q(name_));
    editor_->setAccessibleName(Q(name_));
    top->addWidget(label, 1);
  }
  const model::Change change = model::ChangeOf(property);
  change_ = Q(model::Say(change));
  if (outside) AddTag(*top, change);
  reset_->setObjectName(Q("reset:" + name_));
  reset_->setProperty("class", "Reset");
  reset_->setText("reset");
  reset_->setCursor(Qt::PointingHandCursor);
  reset_->setToolTip("Changed. Back to the default" +
                     (default_.empty() ? "" : ": " + Q(default_)));
  connect(reset_, &QToolButton::clicked, this,
          [this] { emit Told(std::nullopt); });
  top->addWidget(reset_);
  if (outside) {
    outside_ = new QToolButton;
    outside_->setObjectName(Q("outside:" + name_));
    outside_->setProperty("class", "FieldButton");
    outside_->setIconSize({14, 14});
    outside_->setAccessibleName("Set " + Q(name_) + " from outside");
    QSizePolicy keep = outside_->sizePolicy();
    keep.setRetainSizeWhenHidden(true);  // nothing moves under the mouse
    outside_->setSizePolicy(keep);
    connect(outside_, &QToolButton::clicked, this, [this] {
      if (parameter_.empty()) {
        emit OutsideWanted();
      } else {
        emit OutsideUnwanted(parameter_);
      }
    });
    top->addWidget(outside_);
    set_as_ = new QLabel;
    set_as_->setObjectName("SetAs");
    set_as_->setWordWrap(true);
  }
  all->addLayout(top);
  if (!is_switch) all->addWidget(editor_);
  if (!property.blurb.empty()) {
    auto* words = new QLabel(Q(property.blurb));
    words->setObjectName("Muted");
    words->setWordWrap(true);
    words->setTextFormat(Qt::PlainText);
    all->addWidget(words);
  }
  if (set_as_ != nullptr) all->addWidget(set_as_);
  Show(std::nullopt, "");
}

QWidget* Field::Editor(const model::PropertyInfo& property) {
  if (property.kind == "boolean") {
    auto* box = new QCheckBox(Q(name_));
    connect(box, &QCheckBox::toggled, this,
            [this](bool on) { emit Told(on ? "true" : "false"); });
    put_ = [box](const std::string& value, bool) {
      const QSignalBlocker quiet(box);
      box->setChecked(value == "true");
    };
    return box;
  }
  if (property.kind == "enum") {
    auto* list = new ValueList;
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setMinimumContentsLength(6);  // not its longest value's width
    for (const model::EnumValue& e : property.enum_values) {
      list->addItem(Q(e.nick), Q(e.nick));
      list->setItemData(list->count() - 1, Q(e.name), Qt::ToolTipRole);
    }
    connect(list, &QComboBox::activated, this, [this, list](int i) {
      emit Told(list->itemData(i).toString().toStdString());
    });
    put_ = [list](const std::string& value, bool) {
      list->setCurrentIndex(list->findData(Q(value)));
    };
    return list;
  }
  auto* line = new ValueLine;
  line->setPlaceholderText(Q(default_));
  if (const char* what = ChooseWhat(model::FileUseOf(property))) {
    QAction* choose =
        line->addAction(qtui::IconOf(qtui::Icon::kFolder, qtui::Ink::kMuted),
                        QLineEdit::TrailingPosition);
    choose->setObjectName(Q("choose:" + name_));
    choose->setToolTip(what);
    connect(choose, &QAction::triggered, this, [this] { emit FileWanted(); });
  }
  connect(line, &QLineEdit::editingFinished, this, [this, line] {
    if (!line->isModified()) return;  // only looked at
    line->setModified(false);
    const std::string now = line->text().trimmed().toStdString();
    emit Told(now.empty() ? std::nullopt : std::optional(now));
  });
  put_ = [line](const std::string& value, bool set) {
    const QString text = set ? Q(value) : "";
    if (line->text() == text) return;  // the cursor stays where it is
    line->setText(text);
    line->setCursorPosition(0);  // a long one from its beginning
  };
  return line;
}

void Field::Show(const std::optional<std::string>& value,
                 const std::string& parameter) {
  put_(value.value_or(default_), value.has_value());
  parameter_ = parameter;
  changed_ = value.has_value() || !parameter.empty();
  if (editor_->property("changed").toBool() != value.has_value()) {
    Mark(*editor_, value.has_value());
  }
  reset_->setVisible(value.has_value());
  ShowSigns();
}

bool Field::Fits(const QStringList& words) const {
  const QString all = text_ + " " + Q(parameter_);
  return std::ranges::all_of(words, [&all](const QString& word) {
    return all.contains(word, Qt::CaseInsensitive);
  });
}

void Field::SetCanEdit(bool can) {
  can_edit_ = can;
  editor_->setEnabled(can);
  reset_->setEnabled(can);
  ShowSigns();
}

void Field::enterEvent(QEnterEvent* event) {
  ShowSigns();
  QWidget::enterEvent(event);
}

void Field::leaveEvent(QEvent* event) {
  ShowSigns();
  QWidget::leaveEvent(event);
}

void Field::ShowSigns() {
  if (outside_ == nullptr) return;
  const bool is_set = !parameter_.empty();
  outside_->setVisible(is_set || (can_edit_ && underMouse()));
  outside_->setEnabled(can_edit_);
  outside_->setIcon(qtui::IconOf(
      qtui::Icon::kOutside, is_set ? qtui::Ink::kAccent : qtui::Ink::kMuted));
  outside_->setToolTip(is_set ? "No longer set from outside; the value stays"
                              : "Let it be set from outside: when the pipeline "
                                "is run, or used as a template");
  set_as_->setVisible(is_set);
  set_as_->setText("Set from outside as " + Q(parameter_) + ". " + change_);
}

}  // namespace gps::ui
