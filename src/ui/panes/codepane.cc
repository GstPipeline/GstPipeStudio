// codepane.cc – see codepane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/codepane.h"

#include <string>

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QShowEvent>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "qtui/splitter/splitter.h"
#include "ship/native/native.h"
#include "ui/codeview/codeview.h"
#include "ui/panes/doorlist.h"

namespace gps::ui {
namespace {

constexpr int kDoors = 280;  // the list's width, to begin with

QString Q(const std::string& text) { return QString::fromStdString(text); }

QToolButton* Button(const QString& text, const QString& tip, bool checkable) {
  auto* button = new QToolButton;
  button->setObjectName(checkable ? "Choice" : "LinkButton");
  button->setText(text);
  button->setToolTip(tip);
  button->setCheckable(checkable);
  button->setToolButtonStyle(Qt::ToolButtonTextOnly);
  return button;
}

CodeView* View(CodeView::Language language) {
  auto* view = new CodeView(language);
  view->setReadOnly(true);
  return view;
}

}  // namespace

CodePane::CodePane(QWidget* parent)
    : QWidget(parent),
      python_button_(Button("Python", "The pipeline as a Python class", true)),
      cpp_button_(Button("C++", "The pipeline as a C++ class", true)),
      copy_(Button("Copy", "Copies all of it", false)),
      export_(Button("Export…", "Writes it into a folder (Ctrl+E)", false)),
      file_(new QLabel),
      doors_(new DoorList),
      stack_(new QStackedWidget),
      python_view_(View(CodeView::Language::kPython)),
      cpp_view_(View(CodeView::Language::kCpp)),
      why_(new QLabel) {
  auto* bar = new QHBoxLayout;
  bar->setContentsMargins(10, 6, 10, 6);
  bar->setSpacing(4);
  bar->addWidget(python_button_);
  bar->addWidget(cpp_button_);
  bar->addSpacing(10);
  file_->setObjectName("Muted");
  bar->addWidget(file_, 1);
  bar->addWidget(copy_);
  bar->addWidget(export_);
  why_->setWordWrap(true);
  why_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  why_->setMargin(12);
  why_->setObjectName("Muted");
  auto* left = new QWidget;
  auto* column = new QVBoxLayout(left);
  column->setContentsMargins(0, 0, 0, 0);
  column->setSpacing(0);
  auto* title = new QLabel("While it plays, your program can");
  title->setObjectName("SideTitle");
  title->setContentsMargins(14, 8, 8, 4);
  column->addWidget(title);
  column->addWidget(doors_, 1);
  auto* both = new qtui::Splitter(Qt::Horizontal);
  auto* texts = new QWidget;
  texts_ = new QStackedLayout(texts);
  texts_->addWidget(python_view_);
  texts_->addWidget(cpp_view_);
  both->addWidget(left);
  both->addWidget(texts);
  both->setStretchFactor(1, 1);
  both->setChildrenCollapsible(false);
  both->setSizes({kDoors, 3 * kDoors});
  both_ = both;
  stack_->addWidget(both_);
  stack_->addWidget(why_);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addLayout(bar);
  layout->addWidget(stack_, 1);
  python_button_->setChecked(true);
  ShowWhyNot("Draw a pipeline and its code is here.");

  connect(python_button_, &QToolButton::clicked, this,
          [this] { Choose(true); });
  connect(cpp_button_, &QToolButton::clicked, this, [this] { Choose(false); });
  connect(copy_, &QToolButton::clicked, this,
          [this] { QApplication::clipboard()->setText(Q(Shown().Code())); });
  connect(doors_, &DoorList::Clicked, this, [this](const ship::Door& door) {
    Light(door.lines.first, door.lines.last);
  });
  connect(export_, &QToolButton::clicked, this, &CodePane::ExportWanted);
}

CodePane::~CodePane() = default;

void CodePane::Choose(bool python) {
  python_button_->setChecked(python);
  cpp_button_->setChecked(!python);
  if (python == python_) return;
  python_ = python;
  emit Wanted();
}

void CodePane::Show(const ship::Code& code) {
  const ship::CodeFile& own = code.files.front();
  Shown().ShowCode(own.text);
  doors_->Show(code.doors);
  file_->setText(Q(own.name) + " · it needs GStreamer and nothing else");
  copy_->setEnabled(true);
  texts_->setCurrentWidget(&Shown());
  stack_->setCurrentWidget(both_);
}

void CodePane::ShowWhyNot(const std::string& why) {
  why_->setText(Q(why));
  file_->clear();
  copy_->setEnabled(false);
  stack_->setCurrentWidget(why_);
}

void CodePane::Light(int first, int last) {
  Shown().Light(first, last);
  if (first > 0) Shown().GoTo(first);
}

std::string CodePane::text() const {
  return stack_->currentWidget() == why_ ? why_->text().toStdString()
                                         : Shown().Code();
}

void CodePane::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  emit Wanted();
}

}  // namespace gps::ui
