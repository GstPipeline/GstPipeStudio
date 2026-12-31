// editflow.h – what the user does to a pipeline, as edits of the document.
// Secret: what a key, a drop, a property changed or something copied becomes;
// that an element new to the catalog is asked for first, off the GUI thread,
// and edits still come in the order they were made; and that a box moved is
// undone among the document's own steps.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_EDITFLOW_EDITFLOW_H_
#define GPS_UI_EDITFLOW_EDITFLOW_H_

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <QPointF>

#include "commands/commands.h"
#include "doc/arrangement/arrangement.h"
#include "doc/editrules/editrules.h"
#include "doc/library/library.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/view/view.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "qtui/background/background.h"
#include "qtui/dragged/dragged.h"
#include "qtui/prompt/prompt.h"
#include "ui/canvas/canvas.h"

namespace gps::ui {

class EditFlow {
 public:
  struct Hooks {
    std::function<void(int)> busy;  // +1, then -1: the catalog is asked
    std::function<void(const std::string&)> say;
    std::function<void()> changed;   // the document: show it, check it
    std::function<void()> selected;  // other boxes, not by the canvas
    std::function<bool()> running;   // then nothing is changed
    // Pasted text that is no copied elements; false: nor anything else.
    std::function<bool(const std::string&)> pasted;
    // A model was chosen where this box takes the file with its settings.
    std::function<void(const std::string& onnx, const std::string& box)> model;
  };
  // canvas: what is selected in it is what an edit is about. background: the
  // document's, which outlives this.
  EditFlow(doc::Session& session, doc::Library& library, qtui::Prompt& prompt,
           qtui::Background& background, CanvasView& canvas, Hooks hooks);

  void Do(commands::Command command);  // those of the Edit menu
  bool CanUndo() const;
  bool CanRedo() const;
  doc::Arrangement& arrangement() { return arrangement_; }
  const doc::Arrangement& arrangement() const { return arrangement_; }

  // What is added is selected then: the next one goes on from it.
  // near: where it was dropped, in the scene.
  void AddFactory(const std::string& factory,
                  std::optional<QPointF> near = std::nullopt);
  // Behind the one box that is selected, when it can be; else by itself.
  void AddNext(const std::string& factory);
  void AddTemplate(const std::string& name);
  // Behind a src pad, linked, or into the link that is there (doc.editrules);
  // pad "": the one that can. or_alone: added also when it cannot be linked.
  void AddAfter(const std::string& factory, const std::string& box,
                const std::string& pad, bool or_alone);
  // done: when it is; not, when it cannot be.
  void Mend(const doc::Remedy& remedy, std::function<void()> done);
  void Drop(const qtui::Dragged& what, const Selection& on, QPointF at);
  // On a box they are for its setting; elsewhere there is a source for each.
  // A model goes to hooks.model.
  void DropFiles(const std::vector<std::string>& files, const Selection& on,
                 std::optional<QPointF> at);
  void Connect(const doc::Ends& ends);
  void Move(const Boxes& boxes, double dx, double dy);

  // Of what is selected.
  void SetProperty(const std::string& property,
                   const std::optional<std::string>& value);
  void ChooseFile(const std::string& property);  // that it names
  // It becomes one of the document's parameters; its name is asked.
  void AddParameter(const std::string& property);
  void RemoveParameter(const std::string& name);
  void SetCaps(const std::string& caps);
  void SetSinkPadProperty(const std::string& property,
                          const std::optional<std::string>& value);

  // Asks the catalog off the GUI thread for what is not kept yet, then then():
  // in the order asked, whichever answer comes first.
  void WithFactories(const std::vector<std::string>& factories,
                     std::function<void()> then);

 private:
  using Change = std::function<doc::Why(doc::Editor&)>;
  // New boxes, selected.
  using Adding = std::function<std::variant<doc::Editor::Added, std::string>(
      doc::Editor&)>;

  void SetFiles(const doc::ElementView& box, const model::PropertyInfo& setting,
                const std::vector<std::string>& files);
  void Undo();  // the last step: of the document, or a move
  void Redo();
  void Copy() const;
  void Paste();
  void Delete();
  doc::Why PutNew(const Adding& add);  // as Put()
  void AddNew(const Adding& add);      // as Edit()
  doc::Why Put(const Change& change);  // why not: then nothing changed
  void Edit(const Change& change);     // the same, and says why not
  void RunReady();  // the waiting ones at the front whose answer is here

  doc::Session& session_;
  doc::Library& library_;
  qtui::Prompt& prompt_;
  qtui::Background& background_;
  CanvasView& canvas_;
  Hooks hooks_;
  doc::Arrangement arrangement_;  // where the boxes are
  struct Waiting {
    std::function<void()> then;
    bool ready = false;
  };
  std::deque<std::shared_ptr<Waiting>> waiting_;
};

}  // namespace gps::ui

#endif  // GPS_UI_EDITFLOW_EDITFLOW_H_
