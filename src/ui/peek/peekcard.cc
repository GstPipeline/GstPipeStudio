// peekcard.cc – see peekcard.h.
// SPDX-License-Identifier: MIT
#include "ui/peek/peekcard.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <Qt>

#include "doc/peek/peek.h"
#include "doc/trend/trend.h"
#include "qtui/theme/theme.h"
#include "ui/canvas/canvas.h"

namespace gps::ui {
namespace {

constexpr double kWide = 330;
constexpr double kPad = 14;       // from the card's edges
constexpr double kPart = 11;      // between its parts
constexpr double kNear = 4;       // between lines that belong together
constexpr double kChipSide = 7;   // round a trait's words
constexpr double kChipHigh = 20;  // a trait
constexpr double kChipGap = 5;
constexpr double kCourseHigh = 34;
constexpr double kRound = 9;
constexpr int kBeside = 14;  // from the box

QString Q(const std::string& text) { return QString::fromStdString(text); }

QFont Small() { return qtui::UiFont(qtui::kSmallSize); }
QFont Words() { return qtui::UiFont(qtui::kWordsSize); }
QFont Bold(double points) {
  QFont font = qtui::UiFont(points);
  font.setWeight(QFont::DemiBold);
  return font;
}

// A text between two edges, in as many lines as it needs; the y below it.
double Put(QPainter* p, const QFont& font, const QColor& color, double left,
           double right, double y, const QString& text,
           Qt::Alignment side = Qt::AlignLeft) {
  const int flags = static_cast<int>(side | Qt::AlignTop | Qt::TextWordWrap);
  const QRectF room(left, y, right - left, 10'000);
  const QRectF taken = QFontMetricsF(font).boundingRect(room, flags, text);
  if (p != nullptr) {
    p->setFont(font);
    p->setPen(color);
    p->drawText(room, flags, text);
  }
  return y + taken.height();
}

}  // namespace

PeekCard::PeekCard(CanvasView* canvas, Teller tell, QWidget* parent)
    : QFrame(parent), canvas_(canvas), tell_(std::move(tell)) {
  setObjectName("Peek");
  // The mouse goes on to what is below: the card only tells.
  setAttribute(Qt::WA_TransparentForMouseEvents);
  hide();
  connect(canvas, &CanvasView::Rested, this, [this](const std::string& box) {
    peek_ = doc::Peek();
    peek_.box = box;
    Refresh();
  });
  connect(canvas, &CanvasView::Seen, this, [this] {
    if (isVisible()) Refresh();
  });
}

PeekCard::~PeekCard() = default;

void PeekCard::Refresh() {
  const std::string box = peek_.box;
  if (box.empty()) {
    hide();
    return;
  }
  peek_ = tell_(box);
  Place();
  update();
}

void PeekCard::Place() {
  const auto at = canvas_->BoxRect(peek_.box);
  if (!at) {
    hide();
    return;
  }
  resize(static_cast<int>(kWide), static_cast<int>(std::ceil(Draw(nullptr))));
  const QPoint corner = canvas_->mapTo(parentWidget(), QPoint(0, 0));
  const QRect room = canvas_->Free().translated(corner);
  const QRect box = at->translated(corner);
  const bool right = box.right() + kBeside + width() <= room.right();
  const bool left = box.left() - kBeside - width() >= room.left();
  QPoint to(right  ? box.right() + kBeside
            : left ? box.left() - kBeside - width()
                   : box.center().x() - (width() / 2),
            box.top());
  if (!right && !left) {  // over or under it, where there is more room
    const bool under = room.bottom() - box.bottom() >= box.top() - room.top();
    to.setY(under ? box.bottom() + kBeside : box.top() - kBeside - height());
  }
  const auto within = [](int from, int size, int low, int high) {
    return std::max(low, std::min(from, high - size));
  };
  constexpr int kEdge = 6;
  move(within(to.x(), width(), room.left() + kEdge, room.right() - kEdge),
       within(to.y(), height(), room.top() + kEdge, room.bottom() - kEdge));
  show();
  raise();
}

void PeekCard::paintEvent(QPaintEvent* /*event*/) {
  const qtui::Colors& c = qtui::Current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(c.outline, 1));
  p.setBrush(c.raised);
  p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kRound,
                    kRound);
  Draw(&p);
}

double PeekCard::Draw(QPainter* p) const {
  const qtui::Colors& c = qtui::Current();
  const double right = kWide - kPad;
  double y =
      Put(p, Bold(qtui::kNameSize), c.text, kPad, right, kPad, Q(peek_.box));
  if (!peek_.about.empty()) {
    y = Put(p, Small(), c.muted, kPad, right, y + 1, Q(peek_.about));
  }
  for (const doc::Side& side : peek_.in) {
    y = DrawSide(p, y + kPart, "Comes in", side);
  }
  for (const doc::Side& side : peek_.out) {
    y = DrawSide(p, y + kPart, "Goes out", side);
  }
  if (!peek_.facts.empty()) {
    y += kPart;
    if (p != nullptr) {
      p->setPen(QPen(c.line, 1));
      p->drawLine(QPointF(kPad, y), QPointF(right, y));
    }
    for (const doc::Fact& fact : peek_.facts) {
      y = DrawFact(p, y + (kPart * 0.7), fact);
      if (&fact != &peek_.facts.front() || peek_.course.size() < 2) continue;
      y += kNear;
      if (p != nullptr) {
        DrawCourse(*p, QRectF(kPad, y, right - kPad, kCourseHigh));
      }
      y += kCourseHigh;
    }
  }
  if (!peek_.hint.empty()) {
    y = Put(p, Small(), c.muted, kPad, right, y + kPart, Q(peek_.hint));
  }
  return y + kPad;
}

double PeekCard::DrawSide(QPainter* p, double y, const char* word,
                          const doc::Side& side) const {
  const qtui::Colors& c = qtui::Current();
  const double right = kWide - kPad;
  const bool in = word == std::string("Comes in");
  QString head = word;
  if (!side.with.empty()) {
    head += (in ? " from " : " to ") + Q(side.with);
  }
  y = Put(p, Small(), c.muted, kPad, right, y, head);
  const QString kind = side.kind.empty() ? QString("Nothing yet")
                       : side.same       ? QString("The same, unchanged")
                                         : Q(side.kind);
  y = Put(p, Bold(qtui::kWordsSize), c.text, kPad, right, y + 1, kind);
  if (!side.same && !side.traits.empty()) {
    const QFont font = Small();
    const QFontMetricsF metrics(font);
    double x = kPad;
    y += kNear;
    for (const doc::Trait& trait : side.traits) {
      const QString text = Q(trait.text);
      const double wide = metrics.horizontalAdvance(text) + (2 * kChipSide);
      if (x > kPad && x + wide > right) {
        x = kPad;
        y += kChipHigh + kChipGap;
      }
      if (p != nullptr) {
        const QRectF chip(x + 0.5, y + 0.5, wide - 1, kChipHigh - 1);
        p->setPen(trait.changed ? QPen(Qt::NoPen) : QPen(c.line_strong, 1));
        p->setBrush(trait.changed ? c.accent_soft : c.box);
        p->drawRoundedRect(chip, kChipHigh / 4, kChipHigh / 4);
        p->setFont(font);
        p->setPen(trait.changed ? c.accent : c.text);
        p->drawText(chip, Qt::AlignCenter, text);
      }
      x += wide + kChipGap;
    }
    y += kChipHigh;
  }
  if (side.rate.empty()) return y;
  return Put(p, Small(), c.muted, kPad, right, y + kNear, Q(side.rate));
}

double PeekCard::DrawFact(QPainter* p, double y, const doc::Fact& fact) const {
  const qtui::Colors& c = qtui::Current();
  const double right = kWide - kPad;
  const QFont strong = Bold(qtui::kWordsSize);
  const double named = QFontMetricsF(Words()).horizontalAdvance(Q(fact.name));
  // Its value beside its name; a long one below it.
  const bool beside =
      named + QFontMetricsF(strong).horizontalAdvance(Q(fact.value)) + kPart <=
      right - kPad;
  const double below = Put(p, Words(), c.muted, kPad, right, y, Q(fact.name));
  y = beside ? std::max(below, Put(p, strong, c.text, kPad, right, y,
                                   Q(fact.value), Qt::AlignRight))
             : Put(p, strong, c.text, kPad, right, below, Q(fact.value));
  if (fact.more.empty()) return y;
  return Put(p, Small(), c.muted, kPad, right, y, Q(fact.more));
}

// One line over the kept time, from nothing up; its end is now.
void PeekCard::DrawCourse(QPainter& p, const QRectF& area) const {
  const qtui::Colors& c = qtui::Current();
  double highest = 0;
  for (const auto& at : peek_.course) highest = std::max(highest, at.value);
  const double top = doc::ScaleTop(highest);
  const double end = peek_.course.back().ms;
  const auto first = std::ranges::find_if(
      peek_.course, [](const auto& at) { return at.value >= 0; });
  if (first == peek_.course.end()) return;
  const double span = std::max(end - first->ms, 1.0);
  constexpr double kDot = 3;
  const QRectF in = area.adjusted(0, kDot, -kDot, -1);
  p.setPen(QPen(c.line, 1));
  p.drawLine(QPointF(area.left(), in.bottom()),
             QPointF(area.right(), in.bottom()));
  QPainterPath line;
  bool open = false;
  QPointF last;
  for (const auto& at : peek_.course) {
    if (at.value < 0) {
      open = false;  // a gap: not known then
      continue;
    }
    last = {in.right() - ((end - at.ms) / span * in.width()),
            in.bottom() - (at.value / top * in.height())};
    if (open) {
      line.lineTo(last);
    } else {
      line.moveTo(last);
    }
    open = true;
  }
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(c.live, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPath(line);
  if (!open) return;
  p.setPen(QPen(c.raised, 1));
  p.setBrush(c.live);
  p.drawEllipse(last, kDot, kDot);
}

}  // namespace gps::ui
