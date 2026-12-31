// editflow.cc – see editflow.h.
// SPDX-License-Identifier: MIT
#include "ui/editflow/editflow.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QClipboard>
#include <QPointF>
#include <QString>

#include "commands/commands.h"
#include "detector/nvinfer/nvinfer.h"
#include "doc/arrangement/arrangement.h"
#include "doc/conffile/conffile.h"
#include "doc/editrules/editrules.h"
#include "doc/filenaming/filenaming.h"
#include "doc/library/library.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/view/view.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/filesetting/filesetting.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "qtui/background/background.h"
#include "qtui/dragged/dragged.h"
#include "qtui/prompt/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/drawing/drawing.h"

namespace gps::ui {
namespace {

using commands::Command;

}  // namespace

EditFlow::EditFlow(doc::Session& session, doc::Library& library,
                   qtui::Prompt& prompt, qtui::Background& background,
                   CanvasView& canvas, Hooks hooks)
    : session_(session),
      library_(library),
      prompt_(prompt),
      background_(background),
      canvas_(canvas),
      hooks_(std::move(hooks)) {}

void EditFlow::Do(Command command) {
  switch (command) {
    case Command::kUndo:
      Undo();
      break;
    case Command::kRedo:
      Redo();
      break;
    case Command::kCut:
      Copy();
      Delete();
      break;
    case Command::kCopy:
      Copy();
      break;
    case Command::kPaste:
      Paste();
      break;
    case Command::kDuplicate: {
      const Boxes boxes = BoxesIn(canvas_.selection());
      AddNew([&](doc::Editor& e) { return e.Duplicate(boxes); });
      break;
    }
    case Command::kDelete:
      Delete();
      break;
    case Command::kArrange:
      arrangement_.LayOut(session_.at());
      canvas_.Redraw();
      break;
    default:
      break;
  }
}

bool EditFlow::CanUndo() const {
  return session_.CanUndo() || arrangement_.CanUndo(session_.at());
}

bool EditFlow::CanRedo() const {
  return session_.CanRedo() || arrangement_.CanRedo(session_.at());
}

void EditFlow::Connect(const doc::Ends& ends) {
  Edit([&](doc::Editor& e) { return e.Connect(ends, ""); });
}

void EditFlow::Move(const Boxes& boxes, double dx, double dy) {
  arrangement_.Move(session_.at(), boxes, dx, dy);
}

void EditFlow::Undo() {
  if (arrangement_.CanUndo(session_.at())) {
    arrangement_.Undo();
    canvas_.Redraw();
    return;
  }
  session_.Undo();
  hooks_.changed();
}

void EditFlow::Redo() {
  if (arrangement_.CanRedo(session_.at())) {
    arrangement_.Redo();
    canvas_.Redraw();
    return;
  }
  session_.Redo();
  hooks_.changed();
}

// On the clipboard a part is .conf text: another tab, another studio and
// gps-edit read it.
void EditFlow::Copy() const {
  const Boxes boxes = BoxesIn(canvas_.selection());
  QApplication::clipboard()->setText(QString::fromStdString(
      doc::WriteConf(doc::PartOf(session_.graph(), boxes))));
}

void EditFlow::Paste() {
  const std::string text = QApplication::clipboard()->text().toStdString();
  const auto read = doc::ReadConf(text);
  const auto* part = std::get_if<model::Graph>(&read);
  if (!part) {
    if (!hooks_.pasted(text)) {
      hooks_.say(
          "Nothing to paste: copy elements, a gst-launch command or a link to "
          "a pipeline first");
    }
    return;
  }
  WithFactories(doc::FactoriesOf(session_, *part), [this, part = *part] {
    AddNew([&](doc::Editor& e) { return e.Append(part); });
  });
}

doc::Why EditFlow::PutNew(const Adding& add) {
  Boxes made;
  if (auto why = Put([&](doc::Editor& e) -> doc::Why {
        const auto added = add(e);
        if (const auto* no = std::get_if<std::string>(&added)) return *no;
        const auto& names = std::get<doc::Editor::Added>(added).names;
        made.insert(names.begin(), names.end());
        return std::nullopt;
      })) {
    return why;
  }
  canvas_.Select(Of(made));
  hooks_.selected();
  return std::nullopt;
}

void EditFlow::AddNew(const Adding& add) {
  if (const auto why = PutNew(add)) hooks_.say(*why);
}

void EditFlow::Delete() {
  const Selection selection = canvas_.selection();
  if (const auto* key = std::get_if<model::SrcPadKey>(&selection)) {
    Edit([&](doc::Editor& e) {
      return e.Disconnect(key->element, model::PadText(*key));
    });
    return;
  }
  Edit([&](doc::Editor& e) -> doc::Why {
    for (const std::string& box : BoxesIn(selection)) {
      if (auto why = e.Remove(box, false)) return why;
    }
    return std::nullopt;
  });
}

void EditFlow::AddFactory(const std::string& factory,
                          std::optional<QPointF> near) {
  WithFactories({factory}, [this, factory, near] {
    if (near) arrangement_.PutNext(layoutengine::Placed{near->x(), near->y()});
    AddNew([&](doc::Editor& e) { return e.Add(factory, {}); });
    arrangement_.PutNext(std::nullopt);
  });
}

void EditFlow::AddNext(const std::string& factory) {
  if (const auto* box = std::get_if<std::string>(&canvas_.selection())) {
    AddAfter(factory, *box, "", true);
  } else {
    AddFactory(factory);
  }
}

void EditFlow::AddAfter(const std::string& factory, const std::string& box,
                        const std::string& pad, bool or_alone) {
  WithFactories({factory}, [this, factory, box, pad, or_alone] {
    const doc::Why why = PutNew(
        [&](doc::Editor& e) { return e.AddAfter(factory, {}, box, pad); });
    if (!why) return;
    if (!or_alone) {
      hooks_.say(*why);
      return;
    }
    AddNew([&](doc::Editor& e) { return e.Add(factory, {}); });
    hooks_.say("Added, but not linked: " + *why);
  });
}

void EditFlow::Mend(const doc::Remedy& remedy, std::function<void()> done) {
  WithFactories(
      doc::FactoriesOf(remedy), [this, remedy, done = std::move(done)] {
        if (const doc::Why why =
                Put([&remedy](doc::Editor& e) { return doc::Do(e, remedy); })) {
          hooks_.say(*why);
        } else {
          done();
        }
      });
}

void EditFlow::Drop(const qtui::Dragged& what, const Selection& on,
                    QPointF at) {
  if (what.is_template) {
    AddTemplate(what.name);
  } else if (const auto* box = std::get_if<std::string>(&on)) {
    AddAfter(what.name, *box, "", true);
  } else if (const auto* link = std::get_if<model::SrcPadKey>(&on)) {
    AddAfter(what.name, link->element, model::PadText(*link), true);
  } else {
    AddFactory(what.name, at);
  }
}

void EditFlow::AddTemplate(const std::string& name) {
  const auto content = session_.templates()(name);
  const auto* g = std::get_if<model::Graph>(&content);
  WithFactories(
      g ? doc::FactoriesOf(session_, *g) : std::vector<std::string>{},
      [this, name] {
        AddNew([&](doc::Editor& e) { return e.AddTemplate(name, {}); });
      });
}

void EditFlow::SetProperty(const std::string& property,
                           const std::optional<std::string>& value) {
  const auto* id = std::get_if<std::string>(&canvas_.selection());
  if (!id) return;
  const std::string element = *id;
  Edit([&](doc::Editor& e) {
    return e.SetProperties(element, {{property, value}});
  });
}

void EditFlow::ChooseFile(const std::string& property) {
  const auto* id = std::get_if<std::string>(&canvas_.selection());
  if (!id) return;
  const doc::Shown shown = doc::BoxShows(session_, library_, *id);
  const auto* box = std::get_if<doc::ElementView>(&shown);
  if (!box) return;
  const auto& all = box->info.properties;
  const auto it = std::ranges::find(all, property, &model::PropertyInfo::name);
  if (it == all.end()) return;
  const model::FileUse use = model::FileUseOf(*it);
  if (use == model::FileUse::kNone || use == model::FileUse::kElsewhere) return;
  const auto set = box->values.find(property);
  const std::string now = set == box->values.end() ? "" : set->second;
  const std::string folder = session_.folder();
  const std::string at = doc::LookFrom(use, now, folder);
  const bool settings = box->info.entry.factory == "nvinfer" &&
                        property == detector::kSettingsProperty;
  const std::string title =
      property + " of " + *id +
      (settings ? ", or a model of yours: its .onnx file" : "");
  std::vector<std::string> chosen;
  if (use == model::FileUse::kFolder) {
    if (auto path = prompt_.AskFolder(title)) chosen = {std::move(*path)};
  } else if (use == model::FileUse::kWritten) {
    if (auto path = prompt_.AskNewFile(title, at)) chosen = {std::move(*path)};
  } else {
    chosen = prompt_.AskFiles(title, at, use == model::FileUse::kAddresses);
  }
  if (chosen.empty()) return;
  if (settings && detector::IsModel(chosen.front())) {
    hooks_.model(chosen.front(), *id);
    return;
  }
  SetProperty(property, doc::NameFiles(use, chosen, now, folder));
}

void EditFlow::AddParameter(const std::string& property) {
  const auto* id = std::get_if<std::string>(&canvas_.selection());
  if (!id) return;
  const std::string element = *id;
  const doc::Values taken = doc::ParametersOf(session_);
  const auto name = prompt_.AskName(
      "Set " + property + " from outside",
      "The parameter's name, as in: gps-run <file> <name>=<value>",
      taken.contains(property) ? element + "_" + property : property);
  if (!name) return;
  if (taken.contains(*name)) {
    prompt_.ShowError("There is a parameter named " + *name +
                      " already: it sets " + taken.at(*name));
    return;
  }
  Edit([&](doc::Editor& e) { return e.Expose(*name, element, property); });
}

void EditFlow::RemoveParameter(const std::string& name) {
  Edit([&](doc::Editor& e) { return e.Unexpose(name); });
}

void EditFlow::SetCaps(const std::string& caps) {
  const auto* key = std::get_if<model::SrcPadKey>(&canvas_.selection());
  if (!key) return;
  const model::SrcPadKey link = *key;
  Edit([&](doc::Editor& e) {
    return e.SetCaps(link.element, model::PadText(link), caps);
  });
}

void EditFlow::SetSinkPadProperty(const std::string& property,
                                  const std::optional<std::string>& value) {
  const auto* key = std::get_if<model::SrcPadKey>(&canvas_.selection());
  if (!key) return;
  const model::SrcPadKey link = *key;
  Edit([&](doc::Editor& e) {
    return e.SetSinkPadProperties(link.element, model::PadText(link),
                                  {{property, value}});
  });
}

doc::Why EditFlow::Put(const Change& change) {
  // The canvas takes the mouse during a run: boxes may be moved then.
  if (std::string why = commands::WhyOff(
          Command::kDelete,
          {.has_selection = true, .running = hooks_.running()});
      !why.empty()) {
    hooks_.selected();  // a field shows what was typed: not so
    return why;
  }
  doc::Why why = session_.Edit([&](model::Graph& g) {
    doc::Editor editor(g, library_, session_.templates());
    return change(editor);
  });
  if (!why) {
    arrangement_.Edited();
    hooks_.changed();
  }
  return why;
}

void EditFlow::Edit(const Change& change) {
  if (const auto why = Put(change)) hooks_.say(*why);
}

void EditFlow::WithFactories(const std::vector<std::string>& factories,
                             std::function<void()> then) {
  auto waiting = std::make_shared<Waiting>(Waiting{std::move(then)});
  waiting_.push_back(waiting);
  const std::vector<std::string> missing = library_.Missing(factories);
  if (missing.empty()) {
    waiting->ready = true;
    RunReady();
    return;
  }
  hooks_.busy(+1);
  background_.Run([this, missing] { library_.Prefetch(missing); },
                  [this, waiting] {
                    hooks_.busy(-1);
                    waiting->ready = true;
                    RunReady();
                  });
}

void EditFlow::RunReady() {
  while (!waiting_.empty() && waiting_.front()->ready) {
    const std::function<void()> then = std::move(waiting_.front()->then);
    waiting_.pop_front();
    then();
  }
}

}  // namespace gps::ui
