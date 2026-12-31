// modelview.h – the window in which a detector of one's own is tried.
// Secret: how it looks: what is asked when the file leaves it open, what is
// told while it works, and the rows of pictures one of which is chosen. What is
// tried, and what becomes of it, is ui.modelflow's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_MODELVIEW_MODELVIEW_H_
#define GPS_UI_MODELVIEW_MODELVIEW_H_

#include <string>

#include <QDialog>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include "detector/fitting/fitting.h"

class QButtonGroup;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QVBoxLayout;
class QWidget;

namespace gps::ui {

class ModelView : public QDialog {
  Q_OBJECT

 public:
  // video: what it is tried on, unless another address is given; "": the street
  // that comes with DeepStream.
  ModelView(const std::string& onnx, const detector::Told& told,
            const std::string& video, QWidget* parent);

  void ShowVideo(const std::string& address);
  void Tell(const std::string& words);  // what is done now
  void Show(const detector::Fitted& fitted);
  void ShowWhy(const std::string& why);  // it did not work: the questions again

 signals:
  void TryWanted(const gps::detector::Request& request);
  void StopWanted();
  void VideoWanted();                           // a file for the address
  void PictureWanted(const std::string& file);  // larger
  void Chosen(int preparation);                 // it is used like this

 private:
  QWidget* Questions(const detector::Told& told);
  QWidget* AtWork();
  QWidget* Found();
  void Try();
  void Since();

  std::string onnx_;
  QStackedWidget* pages_;

  QPlainTextEdit* names_ = nullptr;  // none: the file says them
  QSpinBox* width_ = nullptr;        // the same
  QSpinBox* height_ = nullptr;
  QLineEdit* video_;
  QLabel* why_;

  QLabel* doing_;
  QLabel* since_;
  QElapsedTimer began_;
  QTimer second_;

  QLabel* reads_;
  QLabel* question_;
  QVBoxLayout* rows_;
  QButtonGroup* ways_;
  QPushButton* use_;
};

}  // namespace gps::ui

#endif  // GPS_UI_MODELVIEW_MODELVIEW_H_
