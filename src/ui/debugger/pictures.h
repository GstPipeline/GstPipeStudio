// pictures.h – ui.debugger's own part, not its face: the pictures of one
// moment, beside each other or one over the other with a line to drag.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_DEBUGGER_PICTURES_H_
#define GPS_UI_DEBUGGER_PICTURES_H_

#include <string>
#include <vector>

#include <QEvent>
#include <QImage>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QWidget>

namespace gps::ui {

struct NamedPicture {
  std::string name;
  QImage image;  // null: none came
};

class Pictures : public QWidget {
 public:
  Pictures();
  void Show(std::vector<NamedPicture> pictures);
  // wipe: needs two pictures, else they stay beside each other.
  void SetMode(bool wipe, bool names);

 protected:
  void mousePressEvent(QMouseEvent* event) override { Drag(*event); }
  void mouseMoveEvent(QMouseEvent* event) override { Drag(*event); }
  void changeEvent(QEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

 private:
  bool Wipes() const;
  void Drag(const QMouseEvent& event);

  std::vector<NamedPicture> pictures_;
  bool wipe_ = false, names_ = true;
  double line_ = 0.5;  // of the width
};

}  // namespace gps::ui

#endif  // GPS_UI_DEBUGGER_PICTURES_H_
