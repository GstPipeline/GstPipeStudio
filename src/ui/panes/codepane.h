// codepane.h – the pipeline as code, to read, copy and take along.
// Secret: how it is shown: what a program can do with it beside its text, a
// language to choose, the lit lines of what is selected, and what stands there
// while there is no code.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PANES_CODEPANE_H_
#define GPS_UI_PANES_CODEPANE_H_

#include <string>

#include <QObject>
#include <QShowEvent>
#include <QWidget>

#include "ship/native/native.h"

class QLabel;
class QStackedLayout;
class QStackedWidget;
class QToolButton;

namespace gps::ui {

class CodeView;
class DoorList;

class CodePane : public QWidget {
  Q_OBJECT

 public:
  explicit CodePane(QWidget* parent = nullptr);
  CodePane(const CodePane&) = delete;
  CodePane& operator=(const CodePane&) = delete;
  ~CodePane() override;

  bool IsPython() const { return python_; }  // or C++
  void Choose(bool python);
  // code: its first file is shown, and its doors.
  void Show(const ship::Code& code);
  void ShowWhyNot(const std::string& why);
  void Light(int first, int last);  // these lines, and goes there; 0: none
  std::string text() const;         // what is shown, code or why not
  DoorList& Doors() const { return *doors_; }

 signals:
  void Wanted();  // it is looked at, or in the other language
  void ExportWanted();

 protected:
  void showEvent(QShowEvent* event) override;

 private:
  CodeView& Shown() const { return python_ ? *python_view_ : *cpp_view_; }

  bool python_ = true;
  QToolButton* python_button_;
  QToolButton* cpp_button_;
  QToolButton* copy_;
  QToolButton* export_;
  QLabel* file_;
  DoorList* doors_;
  QWidget* both_ = nullptr;  // the doors and the text
  QStackedLayout* texts_ = nullptr;
  QStackedWidget* stack_;
  CodeView* python_view_;
  CodeView* cpp_view_;
  QLabel* why_;
};

}  // namespace gps::ui

#endif  // GPS_UI_PANES_CODEPANE_H_
