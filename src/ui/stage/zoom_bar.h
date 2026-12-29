// zoom_bar.h – how large the pipeline is seen, told and changed with a press.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_STAGE_ZOOM_BAR_H_
#define GPS_UI_STAGE_ZOOM_BAR_H_

#include <QFrame>

class QToolButton;
class QWidget;

namespace gps::ui {

class CanvasView;

class ZoomBar : public QFrame {
 public:
  explicit ZoomBar(CanvasView* canvas, QWidget* parent = nullptr);

 private:
  QToolButton* size_;
};

}  // namespace gps::ui

#endif  // GPS_UI_STAGE_ZOOM_BAR_H_
