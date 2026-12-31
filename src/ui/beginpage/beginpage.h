// beginpage.h – what an empty pipeline says: how one begins.
// Secret: its words, and the ways it offers.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_BEGINPAGE_BEGINPAGE_H_
#define GPS_UI_BEGINPAGE_BEGINPAGE_H_

#include <QObject>
#include <QWidget>

class QToolButton;

namespace gps::ui {

class BeginPage : public QWidget {
  Q_OBJECT

 public:
  explicit BeginPage(QWidget* parent = nullptr);
  // DeepStream is here: a detector at work comes first.
  void OfferStreet();

 signals:
  void StreetWanted();       // what DeepStream finds in a street
  void TestPictureWanted();  // a pipeline that shows one, to go on from
  void OpenWanted();         // a pipeline there is
  void ExampleWanted();      // one of those that come with the studio
  void ModelWanted();        // a detector of one's own, tried
  void OwnWanted();          // an element of one's own
 private:
  QToolButton* street_;
  QToolButton* picture_;
};

}  // namespace gps::ui

#endif  // GPS_UI_BEGINPAGE_BEGINPAGE_H_
