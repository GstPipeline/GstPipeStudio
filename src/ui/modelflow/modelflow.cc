// modelflow.cc – see modelflow.h.
// SPDX-License-Identifier: MIT
#include "ui/modelflow/modelflow.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QWidget>
#include <Qt>

#include "detector/fitting/fitting.h"
#include "os/files/files.h"
#include "qtui/background/background.h"
#include "qtui/prompt/prompt.h"
#include "ui/modelview/modelview.h"

namespace gps::ui {

ModelFlow::ModelFlow(Fit fit, qtui::Prompt& prompt,
                     qtui::Background& background, QWidget* over,
                     std::function<void(const Use&)> use)
    : fit_(std::move(fit)),
      prompt_(prompt),
      background_(background),
      over_(over),
      use_(std::move(use)),
      receiver_(std::make_unique<QObject>()) {}

void ModelFlow::Begin(std::string onnx, const std::string& box,
                      const std::string& video) {
  if (onnx.empty()) {
    const auto chosen =
        prompt_.AskFiles("A detector of yours: its .onnx file", "", false);
    if (chosen.empty()) return;
    onnx = chosen.front();
  }
  const auto asked = detector::Ask(onnx);
  if (const auto* why = std::get_if<std::string>(&asked)) {
    prompt_.ShowError(*why);
    return;
  }
  Cancel();
  box_ = box;
  auto* view = new ModelView(onnx, std::get<detector::Told>(asked), video,
                             over_ == nullptr ? nullptr : over_->window());
  view_ = view;
  QObject::connect(view, &ModelView::TryWanted, view,
                   [this](const detector::Request& request) { Try(request); });
  QObject::connect(view, &ModelView::StopWanted, view, [this] {
    if (stop_) *stop_ = true;
  });
  QObject::connect(view, &ModelView::VideoWanted, view, [this] {
    const auto chosen =
        prompt_.AskFiles("A video to try the model on", "", false);
    if (!chosen.empty() && view_) {
      view_->ShowVideo(os::FileUriOf(chosen.front()));
    }
  });
  QObject::connect(view, &ModelView::PictureWanted, view,
                   [this](const std::string& file) { prompt_.ShowFile(file); });
  QObject::connect(view, &ModelView::Chosen, view,
                   [this](int preparation) { Take(preparation); });
  QObject::connect(view, &QDialog::rejected, view, [this] {
    if (stop_) *stop_ = true;
  });
  view->show();
}

void ModelFlow::Cancel() {
  if (stop_) *stop_ = true;
  if (view_) view_->close();
}

void ModelFlow::Try(const detector::Request& request) {
  request_ = request;
  const auto stop = stop_ = std::make_shared<std::atomic<bool>>(false);
  auto answer =
      std::make_shared<std::variant<detector::Fitted, std::string>>("");
  const QPointer<ModelView> view = view_;
  background_.Run(
      [fit = fit_, request, stop, answer, view, receiver = receiver_.get()] {
        *answer = fit(
            request,
            [view, receiver](const std::string& words) {
              QMetaObject::invokeMethod(
                  receiver,
                  [view, words] {
                    if (view) view->Tell(words);
                  },
                  Qt::QueuedConnection);
            },
            [stop] { return stop->load(); });
      },
      [this, stop, answer, view] {
        if (!view || stop != stop_) return;  // nobody waits for it any more
        if (const auto* why = std::get_if<std::string>(answer.get())) {
          view->ShowWhy(*stop ? "" : *why);
          return;
        }
        fitted_ = std::get<detector::Fitted>(*answer);
        view->Show(fitted_);
      });
}

void ModelFlow::Take(int preparation) {
  if (const auto why = detector::Take(fitted_, preparation)) {
    prompt_.ShowError(*why);
    return;
  }
  const Use use{box_, fitted_.settings, request_.video};
  if (view_) view_->close();
  use_(use);
}

}  // namespace gps::ui
