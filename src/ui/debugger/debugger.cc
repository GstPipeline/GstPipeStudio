// debugger.cc – see debugger.h.
// SPDX-License-Identifier: MIT
#include "ui/debugger/debugger.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QSize>
#include <QSizePolicy>
#include <QSlider>
#include <QString>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "base64/base64.h"
#include "engine/api/api.h"
#include "engine/comparison/comparison.h"
#include "engine/glimpse/glimpse.h"
#include "engine/policy/policy.h"
#include "model/plan/plan.h"
#include "qtui/background/background.h"
#include "qtui/theme/theme.h"
#include "qtui/words/words.h"
#include "ui/debugger/pictures.h"

namespace gps::ui {
namespace {
using qtui::Q;

constexpr const char* kName = "VisualDebugger";
constexpr int kViews = 4;
constexpr int kThumb = 44;

QImage ImageOf(const std::string& encoded) {
  const std::string bytes = base64::FromLink(encoded);
  return QImage::fromData(reinterpret_cast<const uchar*>(bytes.data()),
                          static_cast<int>(bytes.size()), "JPEG");
}

class Feed final : public engine::RunObserver {
 public:
  void Log(const std::string&) override {}
  void Finished(const engine::RunResult&) override {}
  void Sample(const engine::MetricsSample& sample) override {
    std::lock_guard<std::mutex> guard(lock_);
    for (const auto& p : sample.pictures) {
      if (queue_.size() >= 128) queue_.pop_front();
      queue_.push_back(p);
    }
  }
  std::deque<engine::Preview> Take() {
    std::deque<engine::Preview> result;
    std::lock_guard<std::mutex> guard(lock_);
    result.swap(queue_);
    return result;
  }

 private:
  std::mutex lock_;
  std::deque<engine::Preview> queue_;
};

class Debugger final : public QDialog {
 public:
  Debugger(QWidget* parent, engine::Engine& engine, model::Plan plan,
           std::vector<engine::PadReport> pads, std::vector<std::string> chosen)
      : QDialog(parent),
        engine_(engine),
        plan_(std::move(plan)),
        pads_(std::move(pads)) {
    setObjectName(kName);
    setWindowTitle("Visual Debugger");
    resize(1040, 680);
    auto* all = new QVBoxLayout(this);
    all->setContentsMargins(18, 16, 18, 16);
    all->setSpacing(12);
    auto* top = new QHBoxLayout;
    auto* heading = new QLabel("Inspect a frame");
    QFont font = qtui::UiFont(14);
    font.setBold(true);
    heading->setFont(font);
    top->addWidget(heading);
    top->addStretch();
    pair_.setAccessibleName("Compare outputs");
    pair_.setVisible(false);
    top->addWidget(&pair_);
    top->addWidget(&labels_);
    top->addWidget(&wipe_);
    top->addWidget(&start_);
    all->addLayout(top);
    auto* ports = new QHBoxLayout;
    for (int i = 0; i < kViews; ++i) {
      auto* box = new QComboBox;
      box->setObjectName("InspectPad" + QString::number(i));
      box->setAccessibleName("Output " + QString::number(i + 1));
      box->setMinimumContentsLength(10);
      box->setSizeAdjustPolicy(
          QComboBox::AdjustToMinimumContentsLengthWithIcon);
      ports->addWidget(box, 1);
      boxes_.push_back(box);
    }
    all->addLayout(ports);
    all->addWidget(&view_, 1);
    auto* bar = new QHBoxLayout;
    bar->addWidget(&freeze_);
    bar->addWidget(&prev_);
    bar->addWidget(&next_);
    bar->addWidget(&history_, 1);
    bar->addWidget(&time_);
    all->addLayout(bar);
    status_.setTextFormat(Qt::PlainText);
    status_.setWordWrap(true);
    all->addWidget(&status_);
    auto* strip = new QHBoxLayout;
    for (int i = 0; i < kViews; ++i) {
      auto* stage = new QToolButton;
      stage->setObjectName("Choice");
      stage->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
      stage->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
      stage->setIconSize(QSize(kThumb, kThumb));
      stage->setCheckable(true);
      stage->setVisible(false);
      connect(stage, &QToolButton::clicked, this, [this, i] {
        if (anchor_ < 0) {
          anchor_ = i;
        } else {
          const int first = std::exchange(anchor_, -1);
          const std::pair wanted{std::min(i, first), std::max(i, first)};
          const auto at = std::find(pairs_.begin(), pairs_.end(), wanted);
          // "All outputs" comes first, and is what the same one twice means.
          pair_.setCurrentIndex(
              at == pairs_.end() ? 0
                                 : static_cast<int>(at - pairs_.begin()) + 1);
        }
        Show();
      });
      strip->addWidget(stage, 1);
      stages_.push_back(stage);
    }
    all->addLayout(strip);
    history_.setAccessibleName("Recent samples");
    history_.setRange(0, 0);
    labels_.setChecked(true);
    start_.setEnabled(false);
    start_.setDefault(false);
    Controls();
    connect(&start_, &QPushButton::clicked, this, [this] {
      if (active_) {
        Stop();
      } else {
        Start();
      }
    });
    connect(&freeze_, &QPushButton::clicked, this, [this] {
      frozen_ = !frozen_;
      if (!frozen_) Refresh(true);
      Controls();
    });
    connect(&prev_, &QPushButton::clicked, this, [this] { Step(-1); });
    connect(&next_, &QPushButton::clicked, this, [this] { Step(1); });
    connect(&history_, &QSlider::sliderPressed, this, [this] {
      frozen_ = true;
      Controls();
    });
    connect(&history_, &QSlider::valueChanged, this, [this] { Show(); });
    connect(&pair_, &QComboBox::currentIndexChanged, this, [this] {
      anchor_ = -1;
      Show();
    });
    connect(&wipe_, &QCheckBox::toggled, this, [this] {
      Mode();
      Show();
    });
    connect(&labels_, &QCheckBox::toggled, this, [this] { Mode(); });
    connect(&timer_, &QTimer::timeout, this, [this] { Refresh(); });
    background_.Run(
        [this] { choices_ = engine::VideoOutputs(engine_, pads_); },
        [this, chosen = std::move(chosen)] {
          const auto first = engine::Around(plan_, choices_, chosen);
          for (std::size_t i = 0; i < boxes_.size(); ++i) {
            auto* box = boxes_[i];
            box->addItem("Unused");
            for (const auto& name : choices_) box->addItem(Q(name));
            if (i < first.size()) box->setCurrentText(Q(first[i]));
          }
          start_.setEnabled(!choices_.empty());
          status_.setText(
              choices_.empty()
                  ? "There is no picture to look at: no element gives "
                    "unpacked video."
                  : "Plays the pipeline as it was checked, on its own: "
                    "nothing is shown, written or sent. Cameras and models "
                    "start as in a run.");
        });
  }

 public:
  Debugger(const Debugger&) = delete;
  Debugger& operator=(const Debugger&) = delete;
  ~Debugger() override { stop_ = true; }  // background_ waits for the run
  bool Plays() const { return active_; }

 protected:
  void done(int result) override {
    if (active_) {
      closing_ = true;
      Stop();
      return;
    }
    QDialog::done(result);
  }

 private:
  void Start() {
    names_.clear();
    for (auto* box : boxes_) {
      if (box->currentIndex() > 0) {
        names_.push_back(box->currentText().toStdString());
      }
    }
    active_ = true;
    frozen_ = false;
    stop_ = false;
    error_.clear();
    feed_ = std::make_shared<Feed>();
    samples_ = engine::Comparisons(names_.size());
    rows_.clear();
    anchor_ = -1;
    for (auto* stage : stages_) stage->setVisible(false);
    pairs_.clear();
    pair_.clear();
    pair_.addItem("All outputs");
    for (int i = 0; i < static_cast<int>(names_.size()); ++i) {
      for (int j = i + 1; j < static_cast<int>(names_.size()); ++j) {
        pairs_.emplace_back(i, j);
        pair_.addItem(QString("Outputs %1 and %2").arg(i + 1).arg(j + 1));
      }
    }
    pair_.setVisible(names_.size() > 2);
    view_.Show({});
    history_.setRange(0, 0);
    time_.clear();
    status_.setText("Starting inspection…");
    start_.setText("Stop");
    for (auto* box : boxes_) box->setVisible(false);
    Controls();
    timer_.start(60);
    background_.Run(
        [this] {
          auto built = engine::Inspect(engine_, plan_, pads_, names_);
          if (const auto* why = std::get_if<std::string>(&built)) {
            error_ = *why;
            return;
          }
          if (stop_) return;
          const auto& job = std::get<engine::Inspection>(built);
          auto run = engine_.Run(job.plan, {}, job.options, feed_);
          auto result = run.WaitUntil([this] { return stop_.load(); },
                                      engine::policy::kStopPollMs);
          if (result.end == engine::RunResult::End::kError ||
              result.end == engine::RunResult::End::kRefused) {
            error_ = result.message;
          }
        },
        [this] {
          active_ = false;
          timer_.stop();
          if (closing_) {
            reject();
            return;
          }
          Refresh();
          for (auto* box : boxes_) box->setVisible(true);
          start_.setEnabled(true);
          start_.setText("Start inspection");
          if (!error_.empty()) {
            status_.setText(Q(error_));
          } else if (rows_.empty()) {
            status_.setText("No picture came out of these outputs.");
          } else {
            Show();
          }
          Controls();
        });
  }
  void Stop() {
    stop_ = true;
    start_.setEnabled(false);
    status_.setText("Stopping inspection…");
  }
  void Step(int by) {
    frozen_ = true;
    history_.setValue(history_.value() + by);
    Controls();
  }
  void Refresh(bool force = false) {
    const auto incoming = feed_->Take();
    for (const auto& p : incoming) samples_.Add(p);
    if (frozen_ || (!force && incoming.empty() && active_)) return;
    const auto& available = samples_.rows();
    rows_.assign(
        available.end() - std::min<std::ptrdiff_t>(48, available.size()),
        available.end());
    if (rows_.empty()) return;
    int index = static_cast<int>(rows_.size()) - 1;
    // A queued downstream model can lag by a full second of video.
    for (int j = index; j >= std::max(0, index - 32); --j) {
      if (rows_[j].Complete()) {
        index = j;
        break;
      }
    }
    history_.blockSignals(true);
    history_.setRange(0, static_cast<int>(rows_.size()) - 1);
    history_.setValue(index);
    history_.blockSignals(false);
    Show();
  }
  void Mode() {
    view_.SetMode(wipe_.isChecked() && wipe_.isEnabled(), labels_.isChecked());
  }
  void Controls() {
    const bool any = !rows_.empty();
    freeze_.setEnabled(any && active_);
    freeze_.setText(frozen_ ? "Resume" : "Freeze");
    prev_.setEnabled(any && history_.value() > 0);
    next_.setEnabled(any && history_.value() < history_.maximum());
    history_.setEnabled(any);
    wipe_.setEnabled(any && can_wipe_);
    Mode();
  }
  void Show() {
    if (rows_.empty()) return;
    const auto& row = rows_[static_cast<std::size_t>(history_.value())];
    const int chosen = pair_.currentIndex() - 1;  // -1: all of them
    std::vector<int> shown;
    engine::Comparison looked = row;
    if (chosen >= 0 && chosen < static_cast<int>(pairs_.size())) {
      const auto [left, right] = pairs_[static_cast<std::size_t>(chosen)];
      shown = {left, right};
      looked = row.Pair(static_cast<std::size_t>(left),
                        static_cast<std::size_t>(right));
    }
    std::vector<NamedPicture> pictures;
    for (int i = 0; i < static_cast<int>(names_.size()); ++i) {
      const auto at = static_cast<std::size_t>(i);
      const QImage image = ImageOf(row.images[at]);
      const bool is_shown =
          std::find(shown.begin(), shown.end(), i) != shown.end();
      auto* stage = stages_[at];
      stage->setVisible(names_.size() > 2);
      stage->setIcon(image.isNull() ? QIcon()
                                    : QIcon(QPixmap::fromImage(image.scaled(
                                          kThumb, kThumb, Qt::KeepAspectRatio,
                                          Qt::SmoothTransformation))));
      stage->setText(
          stage->fontMetrics().elidedText(Q(names_[at]), Qt::ElideMiddle, 155));
      stage->setToolTip(Q(names_[at]));
      stage->setChecked(anchor_ >= 0 ? anchor_ == i : is_shown);
      if (shown.empty() || is_shown) pictures.push_back({names_[at], image});
    }
    view_.Show(std::move(pictures));
    can_wipe_ = looked.images.size() == 2 && looked.Complete();
    time_.setText(QString::number(static_cast<double>(row.pts) / 1e9, 'f', 3) +
                  " s");
    status_.setText(StatusOf(looked));
    Controls();
  }
  QString StatusOf(const engine::Comparison& looked) const {
    if (anchor_ >= 0) {
      return "Pick another output to compare. The same one again shows all.";
    }
    if (names_.size() == 1) return "One output.";
    if (!looked.Complete()) {
      return "One of the outputs gave no picture at this moment.";
    }
    const QString next =
        looked.images.size() > 2 ? " Pick two below to compare them."
        : wipe_.isChecked() ? " Drag the line to compare."
                            : " Turn on Wipe and drag the line to compare.";
    return (looked.Matched()
                ? "The same frame."
                : "About the same time. They come from two sources, or an "
                  "element made a new picture of several.") +
           next;
  }
  engine::Engine& engine_;
  const model::Plan plan_;
  const std::vector<engine::PadReport> pads_;
  std::vector<std::string> choices_, names_;
  std::vector<QComboBox*> boxes_;
  QComboBox pair_;
  std::vector<QToolButton*> stages_;
  std::vector<std::pair<int, int>> pairs_;  // as in pair_, after its first
  int anchor_ = -1;
  bool can_wipe_ = false;
  Pictures view_;
  QPushButton start_{"Start inspection"}, freeze_{"Freeze"}, prev_{"Previous"},
      next_{"Next"};
  QCheckBox labels_{"Labels"}, wipe_{"Wipe"};
  QSlider history_{Qt::Horizontal};
  QLabel time_, status_{"Reading video outputs…"};
  QTimer timer_;
  bool active_ = false, closing_ = false, frozen_ = false;
  std::atomic<bool> stop_{false};
  std::string error_;
  std::shared_ptr<Feed> feed_;
  engine::Comparisons samples_{0};
  std::deque<engine::Comparison> rows_;
  qtui::Background background_;
};
}  // namespace

void ShowDebugger(QWidget* parent, engine::Engine& engine,
                  const model::Plan& plan,
                  const std::vector<engine::PadReport>& pads,
                  const std::vector<std::string>& chosen) {
  if (auto* open = parent->findChild<QDialog*>(kName)) {
    if (static_cast<Debugger*>(open)->Plays()) {
      open->raise();
      open->activateWindow();
      return;
    }
    delete open;  // it was for an earlier check
  }
  auto* debugger = new Debugger(parent, engine, plan, pads, chosen);
  debugger->setAttribute(Qt::WA_DeleteOnClose);
  debugger->show();
}
}  // namespace gps::ui
