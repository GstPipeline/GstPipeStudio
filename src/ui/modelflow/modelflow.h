// modelflow.h – a detector of one's own brought into a pipeline, from the
// window.
// Secret: how detector.fitting runs off the GUI thread and is stopped, how what
// it says reaches ui.modelview, and what is asked with a file dialog.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_MODELFLOW_MODELFLOW_H_
#define GPS_UI_MODELFLOW_MODELFLOW_H_

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <variant>

#include <QObject>
#include <QPointer>

#include "detector/fitting/fitting.h"
#include "qtui/background/background.h"
#include "qtui/prompt/prompt.h"
#include "ui/modelview/modelview.h"

class QWidget;

namespace gps::ui {

class ModelFlow {
 public:
  // detector::Fit with the studio's engine; a test's own.
  using Fit = std::function<std::variant<detector::Fitted, std::string>(
      const detector::Request& request,
      const std::function<void(const std::string&)>& say,
      const std::function<bool()>& stop)>;
  struct Use {             // what the person chose
    std::string box;       // Begin's
    std::string settings;  // nvinfer's config-file-path
    std::string video;     // it was tried on
  };
  // over: what the window with it stands over.
  ModelFlow(Fit fit, qtui::Prompt& prompt, qtui::Background& background,
            QWidget* over, std::function<void(const Use&)> use);
  ModelFlow(const ModelFlow&) = delete;
  ModelFlow& operator=(const ModelFlow&) = delete;
  ~ModelFlow() { Cancel(); }

  // onnx: ""; it is asked for. box: the nvinfer that it is for, or "".
  // video: what the pipeline plays, or "".
  void Begin(std::string onnx, const std::string& box,
             const std::string& video);
  void Cancel();  // the trying, and its window
  ModelView* View() const { return view_; }

 private:
  void Try(const detector::Request& request);
  void Take(int preparation);

  Fit fit_;
  qtui::Prompt& prompt_;
  qtui::Background& background_;
  QWidget* over_;
  std::function<void(const Use&)> use_;
  QPointer<ModelView> view_;  // it goes when it is closed
  std::string box_;
  detector::Request request_;
  detector::Fitted fitted_;
  std::shared_ptr<std::atomic<bool>> stop_;
  std::unique_ptr<QObject>
      receiver_;  // what is said comes to it: gone with this
};

}  // namespace gps::ui

#endif  // GPS_UI_MODELFLOW_MODELFLOW_H_
