// drawing.cc – see drawing.h.
// SPDX-License-Identifier: MIT
#include "ui/drawing/drawing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QBrush>
#include <QColor>
#include <QGraphicsItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStyleOptionGraphicsItem>
#include <QWidget>
#include <Qt>

#include "doc/arrangement/arrangement.h"
#include "doc/diagram/diagram.h"
#include "doc/pace/pace.h"
#include "doc/padrows/padrows.h"
#include "labels/labels.h"
#include "layoutengine/layoutengine.h"
#include "model/graph/graph.h"
#include "model/kind/kind.h"
#include "model/padkey/padkey.h"
#include "nvidia/badge/badge.h"
#include "qtui/theme/theme.h"
#include "routing/routing.h"
#include "ui/boxart/boxart.h"
#include "ui/linkart/linkart.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr double kHit = 8;       // how near a dot a press takes it
constexpr double kStep = 4;      // the dashes go on by this
constexpr double kFaded = 0.25;  // how much is left of what is not looked for
// What lies over what: the links' words over the links, the boxes over both,
// what the hand draws over all.
constexpr double kChosenLink = 1;
constexpr double kOverLinks = 2;
constexpr double kOverWords = 3;
constexpr double kLifted = 4;
constexpr double kOverAll = 5;

QString Q(const std::string& text) { return QString::fromStdString(text); }

// What the box is: an element's factory, a reference's template.
std::string What(const model::Graph& graph, const std::string& id) {
  if (const model::Graph::Element* e = graph.Find(id)) return e->factory;
  for (const model::Graph::Template& t : graph.templates()) {
    const std::string* name = t.Get("template");
    if (t.id == id && name) return "template " + *name;
  }
  return "";
}

// What a pad is, and what can be done with it.
std::string HelpOf(const std::string& box, const doc::PadRow& row) {
  using State = doc::PadRow::State;
  const std::string name = "<b>" + row.name + "</b>: ";
  if (row.state == State::kNever) {
    return name + "a link needs it, but it never came: what goes into " + box +
           " does not hold it.";
  }
  if (!row.is_src) {
    return name +
           (row.state == State::kNew
                ? "one more input of " + box + ", made when you link it."
                : "what " + box + " takes in.") +
           "<br>Drag another element's output here.";
  }
  const std::string next =
      "<br>Click it to choose what comes next, or drag it to another element.";
  switch (row.state) {
    case State::kMaybe:
      return name + "what " + box +
             " may give out: that depends on what goes into it. A check shows "
             "what really comes." +
             next;
    case State::kNew:
      return name + "one more output of " + box + ", made when you link it." +
             next;
    default:
      return name + "what " + box + " gives out." + next;
  }
}

PadFace::Tone ToneOf(doc::PadRow::State state) {
  using State = doc::PadRow::State;
  if (state == State::kThere) return PadFace::Tone::kThere;
  return state == State::kNever ? PadFace::Tone::kNever
                                : PadFace::Tone::kNotYet;
}

BoxFace FaceOf(const model::Graph& graph, const doc::DiagramBox& box,
               const Kinds& kinds) {
  const model::Graph::Element* e = graph.Find(box.id);
  const auto kind = kinds.find(box.id);
  BoxFace face{.name = box.id, .what = What(graph, box.id)};
  face.look = !e                    ? LookOf(model::Kind::kTemplate)
              : kind == kinds.end() ? LookOfUnknown()
                                    : LookOf(kind->second);
  face.nvidia = e && nvidia::Badge("", e->factory);
  for (const doc::PadRow& row : box.pads) {
    face.pads.push_back(
        {row.name, row.is_src, ToneOf(row.state),
         row.is_src && !row.linked && row.state != doc::PadRow::State::kNever});
  }
  return face;
}

// All of the lines; the first alone.
std::vector<labels::Size> SizesOf(const std::vector<std::string>& lines) {
  std::vector<labels::Size> sizes;
  for (const auto& some : {lines, {lines.front()}}) {
    const QSizeF size = SizeOfWords(some);
    sizes.push_back({size.width(), size.height()});
  }
  return sizes;
}

}  // namespace

Boxes BoxesIn(const Selection& selection) {
  if (const auto* id = std::get_if<std::string>(&selection)) return {*id};
  const auto* several = std::get_if<Boxes>(&selection);
  return several ? *several : Boxes{};
}

Selection Of(const Boxes& boxes) {
  if (boxes.empty()) return std::monostate{};
  if (boxes.size() == 1) return *boxes.begin();
  return boxes;
}

class Drawing::Box : public QGraphicsItem {
 public:
  Box(BoxFace face, std::vector<doc::PadRow> rows)
      : face_(std::move(face)), rows_(std::move(rows)), shape_(ShapeOf(face_)) {
    // The links flow beside it: it is not painted anew for that.
    setCacheMode(QGraphicsItem::DeviceCoordinateCache);
    setZValue(kOverWords);
  }
  QRectF boundingRect() const override { return shape_.reach; }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    DrawBox(*p, face_, shape_);
  }

  const std::string& Name() const { return face_.name; }
  const BoxFace& Face() const { return face_; }
  const BoxShape& Form() const { return shape_; }
  QRectF Rect() const { return {pos(), shape_.size}; }
  doc::BoxSize Size() const {
    doc::BoxSize size{shape_.size.width(), shape_.size.height(), {}};
    for (std::size_t i = 0; i < rows_.size(); ++i) {
      size.pads[rows_[i].id] = shape_.dots[i].y();
    }
    return size;
  }
  Pad PadOf(std::size_t row) const {
    const doc::PadRow& pad = rows_[row];
    return {face_.name, pad.id, pad.link, pad.is_src, pos() + shape_.dots[row]};
  }
  const std::vector<doc::PadRow>& PadRows() const { return rows_; }

  void Become(const BoxFace& face) {
    prepareGeometryChange();
    face_ = face;
    shape_ = ShapeOf(face_);
    update();
  }
  // Only what it says of its pace: most of it stays as it is. False: it has
  // not the room for it, and is to Become() another.
  bool Tell(const doc::Pace& pace) {
    if (face_.pace == pace) return true;
    if (!face_.pace || pace.found.empty() != face_.pace->found.empty()) {
      return false;
    }
    face_.pace = pace;
    update(shape_.pace | shape_.found);
    return true;
  }

 private:
  BoxFace face_;
  std::vector<doc::PadRow> rows_;  // of its pads, as they are in the face
  BoxShape shape_;
};

class Drawing::Link : public QGraphicsItem {
 public:
  explicit Link(model::SrcPadKey src) : src_(std::move(src)) {}
  QRectF boundingRect() const override { return ReachOf(way_); }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    if (!way_.empty()) DrawLink(*p, way_, face_);
  }

  const model::SrcPadKey& Src() const { return src_; }
  const routing::Way& GetWay() const { return way_; }
  LinkFace& Face() { return face_; }
  void Go(routing::Way way) {
    prepareGeometryChange();
    way_ = std::move(way);
    update();
  }

 private:
  model::SrcPadKey src_;
  routing::Way way_;
  LinkFace face_;
};

class Drawing::Words : public QGraphicsItem {
 public:
  Words(const QRectF& at, std::vector<std::string> lines)
      : at_(at), lines_(std::move(lines)) {
    setZValue(kOverLinks);
  }
  QRectF boundingRect() const override { return at_; }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    DrawWords(*p, at_, lines_);
  }

 private:
  QRectF at_;
  std::vector<std::string> lines_;
};

class Drawing::Drawn : public QGraphicsItem {
 public:
  Drawn() { setZValue(kOverAll); }
  QRectF boundingRect() const override { return ReachOf(way_); }
  void paint(QPainter* p, const QStyleOptionGraphicsItem* /*option*/,
             QWidget* /*widget*/) override {
    DrawLink(*p, way_, {.drawn = true});
  }
  void Go(QPointF from, QPointF to) {
    prepareGeometryChange();
    way_ =
        routing::Ways({}, {{{from.x(), from.y()}, {to.x(), to.y()}}}).front();
    update();
  }

 private:
  routing::Way way_;
};

Drawing::Drawing() {
  // Few things that are often moved: looked through faster than sorted.
  setItemIndexMethod(QGraphicsScene::NoIndex);
}

Drawing::~Drawing() = default;

void Drawing::Show(const model::Graph& graph, const Pads& pads,
                   const Kinds& kinds, const Seen& seen) {
  clear();
  boxes_.clear();
  names_.clear();
  links_.clear();
  words_.clear();
  sizes_.clear();
  band_ = nullptr;
  drawn_ = nullptr;
  graph_ = graph;
  for (const doc::DiagramBox& b : doc::BoxesOf(graph, pads, seen)) {
    BoxFace face = FaceOf(graph, b, kinds);
    if (!paces_.empty()) face.pace = paces_[b.id];
    const auto mark = marks_.find(b.id);
    if (mark != marks_.end()) face.mark = mark->second;
    auto* box = new Box(std::move(face), b.pads);  // the scene owns it
    addItem(box);
    sizes_[b.id] = box->Size();
    names_.insert(b.id);
    boxes_.push_back(box);
  }
  for (const model::Graph::Link& l : graph.links()) {
    auto* link = new Link(l.src);
    link->Face().live = flowing_;
    addItem(link);
    links_.push_back(link);
  }
  Light(lit_);
}

void Drawing::Put(const doc::Places& places) {
  places_ = places;
  for (Box* box : boxes_) {
    const auto at = places.find(box->Name());
    if (at != places.end()) box->setPos(at->second.x, at->second.y);
    box->setZValue(kOverWords);
  }
  Route();
}

void Drawing::Lift(const Boxes& boxes, QPointF by) {
  for (Box* box : boxes_) {
    const auto at = places_.find(box->Name());
    if (!boxes.contains(box->Name()) || at == places_.end()) continue;
    box->setPos(QPointF(at->second.x, at->second.y) + by);
    box->setZValue(kLifted);
  }
  Route();
}

void Drawing::Route() {
  doc::Places places;
  for (const Box* box : boxes_) {
    places[box->Name()] = {box->pos().x(), box->pos().y()};
  }
  std::vector<routing::Way> ways = doc::WaysOf(graph_, sizes_, places);
  for (std::size_t i = 0; i < links_.size(); ++i) {
    links_[i]->Go(std::move(ways[i]));
  }
  PlaceWords();
}

void Drawing::PlaceWords() {
  for (Words* words : std::exchange(words_, {})) delete words;
  for (Link* link : links_) {
    const auto note = notes_.find(link->Src());
    const bool refused = note != notes_.end() && note->second.refused;
    if (link->Face().refused == refused) continue;
    link->Face().refused = refused;
    link->update();
  }
  std::vector<routing::Rect> boxes;
  for (const Box* box : boxes_) {
    const QRectF at = box->Rect();
    boxes.push_back({at.x(), at.y(), at.width(), at.height()});
  }
  std::vector<routing::Way> ways;
  std::vector<labels::Words> wanted;
  for (const Link* link : links_) {
    ways.push_back(link->GetWay());
    const auto note = notes_.find(link->Src());
    if (note == notes_.end() || note->second.lines.empty()) continue;
    wanted.push_back({ways.size() - 1, SizesOf(note->second.lines)});
  }
  const auto places = labels::Place(boxes, ways, wanted, kWordsAbove);
  for (std::size_t i = 0; i < wanted.size(); ++i) {
    if (!places[i]) continue;
    const Link* link = links_[wanted[i].way];
    std::vector<std::string> lines = notes_.at(link->Src()).lines;
    if (places[i]->size > 0) lines.resize(1);
    const routing::Rect& at = places[i]->at;
    words_.push_back(
        new Words(QRectF(at.x, at.y, at.width, at.height), std::move(lines)));
    words_.back()->setOpacity(link->opacity());
    addItem(words_.back());
  }
}

bool Drawing::ShowPaces(const Paces& paces) {
  const bool none = paces.empty();
  const bool same = none == paces_.empty();
  paces_ = paces;
  bool resized = false;
  for (Box* box : boxes_) {
    if (same && (none || box->Tell(paces_[box->Name()]))) continue;
    BoxFace face = box->Face();
    face.pace.reset();
    if (!none) face.pace = paces_[box->Name()];
    box->Become(face);
    sizes_[box->Name()] = box->Size();
    resized = true;
  }
  return resized;
}

void Drawing::ShowMarks(const Marks& marks) {
  marks_ = marks;
  for (Box* box : boxes_) {
    const auto it = marks.find(box->Name());
    BoxFace face = box->Face();
    face.mark = it == marks.end() ? Mark::kNone : it->second;
    if (face.mark != box->Face().mark) box->Become(face);
  }
}

void Drawing::ShowWords(const LinkNotes& notes) {
  notes_ = notes;
  PlaceWords();
}

void Drawing::Choose(const Selection& selection, const Selection& over) {
  const Boxes chosen = BoxesIn(selection);
  for (Box* box : boxes_) {
    BoxFace face = box->Face();
    face.chosen = chosen.contains(face.name) || over == Selection(face.name);
    if (face.chosen != box->Face().chosen) box->Become(face);
  }
  for (Link* link : links_) {
    const Selection it = link->Src();
    const bool on = it == selection || it == over;
    if (on == link->Face().chosen) continue;
    link->Face().chosen = on;
    link->setZValue(on ? kChosenLink : 0);
    link->update();
  }
}

void Drawing::Light(const std::optional<Boxes>& boxes) {
  lit_ = boxes;
  const auto look = [&](QGraphicsItem* item, bool lit) {
    item->setOpacity(lit || !boxes ? 1 : kFaded);
  };
  for (Box* box : boxes_) look(box, boxes && boxes->contains(box->Name()));
  for (Link* link : links_) look(link, false);
  for (Words* words : words_) look(words, false);
}

void Drawing::Flow(bool on) {
  flowing_ = on;
  passed_ = 0;
  for (Link* link : links_) {
    link->Face().live = on;
    link->Face().passed = 0;
    link->update();
  }
}

std::vector<QRectF> Drawing::Pass() {
  passed_ = std::fmod(passed_ + kStep, kDashes);
  std::vector<QRectF> where;
  for (Link* link : links_) {
    link->Face().passed = passed_;
    const std::vector<QRectF> pieces = PiecesOf(link->GetWay());
    where.insert(where.end(), pieces.begin(), pieces.end());
  }
  return where;
}

void Drawing::Redraw() {
  for (QGraphicsItem* item : items()) item->update();
}

void Drawing::ShowBand(const std::optional<QRectF>& band) {
  if (!band) {
    delete std::exchange(band_, nullptr);
    return;
  }
  if (!band_) {
    constexpr int kThin = 30;
    QColor fill = qtui::Current().accent;
    fill.setAlpha(kThin);
    band_ = addRect(*band, QPen(qtui::Current().accent, 1, Qt::DashLine),
                    QBrush(fill));
    band_->setZValue(kOverAll);
  }
  band_->setRect(*band);
}

void Drawing::ShowDrawn(const std::optional<QPointF>& from, QPointF to) {
  if (!from) {
    delete std::exchange(drawn_, nullptr);
    return;
  }
  if (!drawn_) {
    drawn_ = new Drawn;
    addItem(drawn_);
  }
  drawn_->Go(*from, to);
}

QRectF Drawing::Extent() const {
  QRectF all;
  for (const Box* box : boxes_) all |= box->Rect();
  for (const Link* link : links_) all |= ReachOf(link->GetWay());
  return all;
}

const Drawing::Box* Drawing::Find(const std::string& id) const {
  const auto it = std::ranges::find(boxes_, id, &Box::Name);
  return it == boxes_.end() ? nullptr : *it;
}

std::optional<QRectF> Drawing::RectOf(const Selection& selection) const {
  QRectF all;
  for (const std::string& id : BoxesIn(selection)) {
    if (const Box* box = Find(id)) all |= box->Rect();
  }
  if (const auto* src = std::get_if<model::SrcPadKey>(&selection)) {
    for (const Link* link : links_) {
      if (link->Src() == *src) all |= ReachOf(link->GetWay());
    }
  }
  return all.isNull() ? std::nullopt : std::optional(all);
}

Boxes Drawing::In(const QRectF& area) const {
  Boxes found;
  for (const Box* box : boxes_) {
    if (box->Rect().intersects(area)) found.insert(box->Name());
  }
  return found;
}

bool Drawing::Has(const model::SrcPadKey& link) const {
  return std::ranges::any_of(links_,
                             [&](const Link* l) { return l->Src() == link; });
}

std::optional<QPointF> Drawing::DotOf(const std::string& box,
                                      const std::string& row) const {
  const Box* b = Find(box);
  if (!b) return std::nullopt;
  for (std::size_t i = 0; i < b->PadRows().size(); ++i) {
    if (b->PadRows()[i].id == row) return b->PadOf(i).dot;
  }
  return std::nullopt;
}

std::optional<QPointF> Drawing::MiddleOf(const model::SrcPadKey& link) const {
  for (const Link* l : links_) {
    if (l->Src() != link || l->GetWay().empty()) continue;
    const routing::Point at = routing::MiddleOf(l->GetWay());
    return QPointF(at.x, at.y);
  }
  return std::nullopt;
}

std::optional<std::string> Drawing::BoxAt(QPointF point) const {
  for (const Box* box : boxes_) {
    if (box->Rect().contains(point)) return box->Name();
  }
  return std::nullopt;
}

std::optional<Drawing::Pad> Drawing::PadAt(QPointF point) const {
  for (const Box* box : boxes_) {
    if (!box->boundingRect().translated(box->pos()).contains(point)) continue;
    for (std::size_t i = 0; i < box->Face().pads.size(); ++i) {
      const Pad pad = box->PadOf(i);
      const double right =
          box->Face().pads[i].plus ? PlusAt({0, 0}).x() + kPlus : kHit;
      if (QRectF(pad.dot - QPointF(kHit, kHit), pad.dot + QPointF(right, kHit))
              .contains(point)) {
        return pad;
      }
    }
  }
  return std::nullopt;
}

std::optional<model::SrcPadKey> Drawing::LinkAt(QPointF point) const {
  for (const Link* link : links_) {
    if (Touches(link->GetWay(), point)) return link->Src();
  }
  return std::nullopt;
}

Selection Drawing::Under(QPointF point) const {
  if (const auto box = BoxAt(point)) return *box;
  if (const auto link = LinkAt(point)) return *link;
  return std::monostate{};
}

std::string Drawing::TipAt(QPointF point) const {
  if (const auto pad = PadAt(point)) {
    const auto& rows = Find(pad->box)->PadRows();
    return HelpOf(pad->box,
                  *std::ranges::find(rows, pad->id, &doc::PadRow::id));
  }
  if (const auto id = BoxAt(point)) {
    const Box* box = Find(*id);
    if (box->Face().pace && (box->Form().pace | box->Form().found)
                                .translated(box->pos())
                                .contains(point)) {
      return doc::PaceHelp();
    }
    return "<b>" + Q(*id).toHtmlEscaped().toStdString() + "</b><br>" +
           Q(box->Face().what).toHtmlEscaped().toStdString();
  }
  if (const auto link = LinkAt(point)) {
    const auto note = notes_.find(*link);
    if (note != notes_.end()) return note->second.help;
  }
  return "";
}

}  // namespace gps::ui
