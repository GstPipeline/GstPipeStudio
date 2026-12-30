// peekcard.h – the card that tells of the box the mouse rests on.
// Secret: how what is told is laid out, and where the card stands: beside the
// box, over neither it nor what lies over the canvas. What is told, and in
// which words, is doc.peek's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PEEK_PEEKCARD_H_
#define GPS_UI_PEEK_PEEKCARD_H_

#include <functional>
#include <string>

#include <QFrame>
#include <QRectF>

#include "doc/peek/peek.h"

class QPainter;
class QPaintEvent;
class QWidget;

namespace gps::ui {

class CanvasView;

class PeekCard : public QFrame {
 public:
  using Teller = std::function<doc::Peek(const std::string& box)>;
  // parent: an ancestor of the canvas, or its neighbours'.
  PeekCard(CanvasView* canvas, Teller tell, QWidget* parent);
  PeekCard(const PeekCard&) = delete;
  PeekCard& operator=(const PeekCard&) = delete;
  ~PeekCard() override;

  void Refresh();  // there are other numbers, or another check
  const doc::Peek& shown() const { return peek_; }  // while it is visible

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  // Draws it from the top; painter null: only measures. How high it is.
  double Draw(QPainter* painter) const;
  double DrawSide(QPainter* painter, double y, const char* word,
                  const doc::Side& side) const;
  double DrawFact(QPainter* painter, double y, const doc::Fact& fact) const;
  void DrawCourse(QPainter& painter, const QRectF& area) const;
  void Place();

  CanvasView* canvas_;
  Teller tell_;
  doc::Peek peek_;
};

}  // namespace gps::ui

#endif  // GPS_UI_PEEK_PEEKCARD_H_
