// doorlist.h – what a program can do with the pipeline while it plays.
// Secret: how it is grouped and worded, and how one that the pipeline does not
// allow stands out.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PANES_DOORLIST_H_
#define GPS_UI_PANES_DOORLIST_H_

#include <vector>

#include <QObject>
#include <QScrollArea>

#include "ship/native/native.h"

class QVBoxLayout;

namespace gps::ui {

class DoorList : public QScrollArea {
  Q_OBJECT

 public:
  explicit DoorList(QWidget* parent = nullptr);

  void Show(const std::vector<ship::Door>& doors);

 signals:
  void Clicked(const ship::Door& door);

 private:
  QVBoxLayout* rows_;
  std::vector<ship::Door> doors_;
};

}  // namespace gps::ui

#endif  // GPS_UI_PANES_DOORLIST_H_
