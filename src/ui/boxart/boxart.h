// boxart.h – how a box of a pipeline looks.
// Secret: its measures (as wide as its words, in steps, so that boxes below one
// another often have one width), what is written where, and how it says that it
// is chosen, how fast it works, or what is the matter with it.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_BOXART_BOXART_H_
#define GPS_UI_BOXART_BOXART_H_

#include <optional>
#include <string>
#include <vector>

#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include "doc/pace/pace.h"
#include "ui/look/look.h"

namespace gps::ui {

struct PadFace {
  enum class Tone {
    kThere,
    kNotYet,  // it may come, or is made when it is linked
    kNever    // a link needs it, and it did not come
  };
  std::string name;
  bool is_src = false;
  Tone tone = Tone::kThere;
  bool plus = false;  // a "+" beside it: choose what comes next
};

// A word or two on its edge, which has the same colour.
struct Mark {
  std::string words;  // empty: none
  bool is_error = false;
  bool operator==(const Mark&) const = default;
};

struct BoxFace {
  std::string name;
  std::string what;  // its factory, or "template camera"
  Look look = {};
  bool nvidia = false;
  std::vector<PadFace> pads = {};
  std::optional<doc::Pace> pace = {};  // a line more, while it runs
  Mark mark = {};
  bool chosen = false;
};

struct BoxShape {  // from its upper left corner
  QSizeF size;
  std::vector<QPointF> dots;  // one for each of its pads
  QRectF pace;                // what changes while it runs, and
  QRectF found;               // what a model finds, below it
  QRectF reach;               // all that is drawn, round the box too
};
BoxShape ShapeOf(const BoxFace& face);
QPointF PlusAt(QPointF dot);          // the middle of a pad's "+"
inline constexpr double kPlus = 7.5;  // its radius

void DrawBox(QPainter& painter, const BoxFace& face, const BoxShape& shape);

}  // namespace gps::ui

#endif  // GPS_UI_BOXART_BOXART_H_
