// fitting.cc – see fitting.h.
// SPDX-License-Identifier: MIT
#include "detector/fitting/fitting.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "detector/nvinfer/nvinfer.h"
#include "detector/onnx/onnx.h"
#include "detector/reading/reading.h"
#include "detector/sample/sample.h"
#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "identifier/identifier.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "os/toolchain/toolchain.h"

namespace gps::detector {
namespace {

using Say = std::function<void(const std::string&)>;
using Stop = std::function<bool()>;
using Why = std::optional<std::string>;  // none: it went well

constexpr int kPictures = 30;  // it is tried on so many,
constexpr int kEvery = 30;     // one of so many of the video: one a second
constexpr int kShown = 3;
constexpr const char* kStopped = "Stopped.";

// What a run says goes wrong. TensorRT's own words are the only ones that say
// why a model cannot be used, and they come as lines of the log.
class Listener : public engine::RunObserver {
 public:
  void Log(const std::string& line) override {
    constexpr std::string_view kWrong = "ERROR: [TRT]: ";
    const std::scoped_lock lock(mutex_);
    if (first_.empty() && line.starts_with(kWrong)) {
      first_ = line.substr(kWrong.size());
    }
  }
  void Finished(const engine::RunResult& /*result*/) override {}
  std::string First() {
    const std::scoped_lock lock(mutex_);
    return first_;
  }

 private:
  std::mutex mutex_;
  std::string first_;
};

std::string Quoted(const std::string& text) {
  std::string quoted = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\') quoted += '\\';
    quoted += c;
  }
  return quoted + "\"";
}

// What is the same in all that is done for one request.
struct Work {
  engine::Runner& engine;
  const Say& say;
  const Stop& stop;
  std::string video;

  void Said(const std::string& words) const {
    if (say) say(words);
  }
  bool Stopped() const { return stop && stop(); }

  // The video through nvinfer with this settings file, and on.
  Why Play(const std::string& settings, const std::string& on) const {
    const auto made = engine.Import(
        "nvurisrcbin uri=" + Quoted(video) +
            " drop-frame-interval=" + std::to_string(kEvery) +
            " ! mux.sink_0 nvstreammux name=mux batch-size=1 width=1920 "
            "height=1080 enable-padding=true ! nvinfer config-file-path=" +
            Quoted(settings) + " ! identity eos-after=" +
            std::to_string(kPictures + 1) + " ! " + on,
        0, engine::CancelToken{});
    if (const auto* why = std::get_if<std::string>(&made)) return *why;
    const auto listener = std::make_shared<Listener>();
    engine::RunHandle run =
        engine.Run(std::get<model::Imported>(made).plan, {}, {}, listener);
    const engine::RunResult result = run.WaitUntil([this] { return Stopped(); },
                                                   engine::policy::kStopPollMs);
    if (Stopped()) return kStopped;
    if (result.end == engine::RunResult::End::kEos) return {};
    if (const std::string why = listener->First(); !why.empty()) {
      return "TensorRT cannot run a step of this model: " + why +
             "\nOften it is a step after the model itself: export it without "
             "NMS or end-to-end, or with another opset";
    }
    return result.message;
  }

  // lib<name>.so of <name>.cpp, both in the folder.
  Why Build(const std::string& folder, const std::string& name,
            const std::string& code) const {
    if (auto why = os::WriteFileAtomic(folder + "/" + name + ".cpp", code)) {
      return why;
    }
    if (auto why = os::WriteFileAtomic(folder + "/CMakeLists.txt",
                                       ProjectText(name))) {
      return why;
    }
    const os::TempFolder build("gps-model");
    const os::BuildResult built =
        os::Build({folder, build.path(), {}, {}}, {}, stop);
    std::string why = os::WhyFailed(built);
    if (why.empty()) return {};
    for (const os::Diagnostic& d : built.diagnostics) {
      if (d.severity != "warning" && d.severity != "note") {
        return why + "\n" + d.file + ":" + std::to_string(d.line) + ": " +
               d.message;
      }
    }
    return why;
  }
};

// What is known of the model before it is tried.
struct Known {
  std::string onnx, name;
  std::vector<std::string> names;
  Size picture;
  int preparation = -1;  // -1: not known
};

std::variant<Onnx, std::string> Read(const std::string& file) {
  const auto bytes = os::ReadFile(file);
  if (!bytes) return "cannot read " + file;
  const auto read = ReadOnnx(*bytes);
  if (const auto* why = std::get_if<std::string>(&read)) {
    return file + ": " + *why;
  }
  const Onnx& onnx = std::get<Onnx>(read);
  if (onnx.inputs.size() != 1) {
    std::string wants;
    for (const Onnx::Slot& slot : onnx.inputs) {
      wants += (wants.empty() ? "" : "; ") + InWords(slot);
    }
    return "The model has to work on a picture alone, and this one takes " +
           (wants.empty() ? "nothing" : wants) +
           ". Export it without the others";
  }
  return onnx;
}

std::variant<Known, std::string> KnownOf(const Request& request) {
  const auto read = Read(request.onnx);
  if (const auto* why = std::get_if<std::string>(&read)) return *why;
  const Onnx& onnx = std::get<Onnx>(read);
  Known known;
  known.onnx = os::AbsolutePath(request.onnx);
  known.name = os::NameOf(known.onnx);
  known.name =
      Identifier(known.name.substr(0, known.name.rfind('.')), "model_");
  if (known.name.empty()) known.name = "model";
  known.names = request.names.empty() ? onnx.names : request.names;
  known.picture = request.picture.width > 0 ? request.picture
                                            : Size{onnx.width, onnx.height};
  if (known.picture.width <= 0 || known.picture.height <= 0) {
    return "The file does not say how large the model's picture is. Give the "
           "size it was trained with, often 640";
  }
  if (known.names.empty()) {
    return "The file does not say what the model finds. Give the names of its "
           "classes, in their order";
  }
  // All of theirs take the usual pictures.
  known.preparation = request.preparation < 0 && onnx.author == "Ultralytics"
                          ? 0
                          : request.preparation;
  return known;
}

Setup SetupOf(const Known& known, int preparation) {
  Setup setup;
  setup.onnx = known.onnx;
  setup.engine = EngineOf(known.onnx);
  setup.picture = known.picture;
  setup.classes = static_cast<int>(known.names.size());
  setup.preparation = Preparations().at(static_cast<std::size_t>(preparation));
  return setup;
}

// One way of preparing the pictures: what it gave for each of them. In the
// folder is liblook.so, which writes that into the file numbers.
std::variant<std::vector<Answer>, std::string> Look(
    const Work& work, const Known& known, int preparation,
    const std::string& folder, const std::string& numbers) {
  Setup setup = SetupOf(known, preparation);
  setup.library = folder + "/liblook.so";
  setup.function = FunctionOf("look");
  const std::string settings = folder + "/look.txt";
  if (auto why = os::WriteFileAtomic(settings, SettingsText(setup))) {
    return *why;
  }
  if (auto why = work.Play(settings, "fakesink sync=false")) return *why;
  auto answers = AnswersIn(os::ReadFile(numbers).value_or(""));
  if (!answers) return "It gives numbers of a kind that cannot be read here";
  if (answers->empty()) return "No picture of " + work.video + " came to it";
  // nvinfer is some pictures ahead of the end.
  if (answers->size() > kPictures) answers->resize(kPictures);
  return *std::move(answers);
}

Way WayOf(int preparation, const std::vector<std::vector<Thing>>& things,
          const std::vector<std::string>& names) {
  Way way;
  way.preparation = preparation;
  std::map<int, int> times;
  for (const auto& in_picture : things) {
    for (const Thing& thing : in_picture) {
      way.sureness += thing.score;
      ++times[thing.of_class];
    }
  }
  for (const auto& [of_class, count] : times) {
    way.found.push_back({names.at(static_cast<std::size_t>(of_class)), count});
  }
  std::ranges::stable_sort(way.found, std::ranges::greater{},
                           &Way::Found::times);
  return way;
}

// The pictures with the most things in them, one of each part of the video.
std::vector<int> Moments(const std::vector<std::vector<Thing>>& things) {
  std::vector<int> moments;
  const int all = static_cast<int>(things.size());
  for (int part = 0; part < kShown; ++part) {
    const auto from = things.begin() + all * part / kShown;
    const auto to = things.begin() + all * (part + 1) / kShown;
    if (from == to) continue;
    moments.push_back(static_cast<int>(
        std::ranges::max_element(from, to, {}, &std::vector<Thing>::size) -
        things.begin()));
  }
  return moments;
}

// Which ways are worth a look, one after the other. A model made for small
// numbers sees things everywhere in large ones, and is sure of them; one made
// for large numbers sees nothing in small ones: so the large ones come last,
// and only when nothing was found before.
bool Worth(int preparation, const Known& known, const std::vector<Way>& tried) {
  if (known.preparation >= 0) return preparation == known.preparation;
  return !IsLarge(Preparations().at(static_cast<std::size_t>(preparation))) ||
         std::ranges::all_of(tried,
                             [](const Way& way) { return way.found.empty(); });
}

// The files that stay.
std::variant<Setup, std::string> Written(const Work& work, const Known& known,
                                         const std::string& folder,
                                         const Reading& reading) {
  Setup setup = SetupOf(known, 0);
  setup.labels = folder + "/labels.txt";
  setup.library = folder + "/lib" + known.name + ".so";
  setup.function = FunctionOf(known.name);
  setup.repeated = reading.repeated;
  setup.words = "The model gives " + InWords(reading) + ".";
  std::string labels;
  for (const std::string& name : known.names) labels += name + "\n";
  if (auto why = os::WriteFileAtomic(setup.labels, labels)) return *why;
  if (auto why = work.Build(folder, known.name,
                            ParserText(known.name, reading, setup.words))) {
    return *why;
  }
  return setup;
}

// What it finds at these moments, as DeepStream draws it: <named>-1.png, …
std::variant<std::vector<std::string>, std::string> Shown(
    const Work& work, const Setup& setup, const std::vector<int>& moments,
    const std::string& named) {
  const os::TempFolder folder("gps-model");
  const std::string settings = folder.path() + "/show.txt";
  if (auto why = os::WriteFileAtomic(settings, SettingsText(setup))) {
    return *why;
  }
  if (auto why = work.Play(
          settings,
          "nvdsosd ! nvvideoconvert ! "
          "video/x-raw,format=RGBA,width=1280,height=720 ! videoconvert ! "
          "video/x-raw,format=RGB ! pngenc compression-level=1 ! "
          "multifilesink location=" +
              Quoted(folder.path() + "/%03d.png"))) {
    return *why;
  }
  const std::vector<std::string> taken = os::FilesIn(folder.path(), ".png");
  std::vector<std::string> kept;
  for (const int moment : moments) {
    if (static_cast<std::size_t>(moment) >= taken.size()) continue;
    kept.push_back(named + "-" + std::to_string(kept.size() + 1) + ".png");
    if (auto why = os::CopyFile(taken[static_cast<std::size_t>(moment)],
                                kept.back())) {
      return *why;
    }
  }
  return kept;
}

constexpr std::size_t kKinds = 4;  // told by name

}  // namespace

std::variant<Told, std::string> Ask(const std::string& onnx) {
  const auto read = Read(onnx);
  if (const auto* why = std::get_if<std::string>(&read)) return *why;
  const Onnx& says = std::get<Onnx>(read);
  return Told{{says.width, says.height}, says.names};
}

std::optional<std::string> WhyNotHere() {
  const std::string header = std::string(kDeepStream) + kHeader;
  if (os::Exists(header)) return std::nullopt;
  return "This needs NVIDIA DeepStream, which is not on this computer: " +
         header + " is missing";
}

std::string InWords(const std::vector<Way::Found>& found) {
  std::string words;
  for (std::size_t i = 0; i < std::min(found.size(), kKinds); ++i) {
    words += (i == 0 ? "" : ", ") + std::to_string(found[i].times) + " × " +
             found[i].name;
  }
  if (found.size() > kKinds) {
    const std::size_t more = found.size() - kKinds;
    words += " and " + std::to_string(more) + (more == 1 ? " kind" : " kinds") +
             " more";
  }
  return words.empty() ? "nothing" : words;
}

std::variant<Fitted, std::string> Fit(engine::Runner& engine,
                                      const Request& request, const Say& say,
                                      const Stop& stop) {
  const auto before = KnownOf(request);
  if (const auto* why = std::get_if<std::string>(&before)) return *why;
  const Known& known = std::get<Known>(before);
  if (const auto why = WhyNotHere()) return *why;
  const Work work{engine, say, stop,
                  request.video.empty() ? StreetOf() : request.video};
  const std::string made = EngineOf(known.onnx);
  if (os::WrittenAt(made) < os::WrittenAt(known.onnx)) {
    // DeepStream would go on using it, and say nothing.
    os::Remove(made);
    if (auto why = os::WhyNotWritable(made)) {
      return "DeepStream keeps what it makes of the model beside it, or makes "
             "it again at every start: " +
             *why + ". Copy the model to a folder of yours";
    }
    work.Said(
        "DeepStream makes the model ready for this graphics card. It "
        "takes some minutes, once.");
  }

  const os::TempFolder look("gps-model");
  const std::string numbers = look.path() + "/numbers";
  if (auto why = work.Build(look.path(), "look", LookText("look", numbers))) {
    return *why;
  }
  // The first look says where the boxes are; then the ways are compared.
  Fitted fitted;
  std::optional<Reading> reading;
  std::string why_not;
  std::map<int, std::vector<std::vector<Thing>>> things;
  for (int way = 0; way < static_cast<int>(Preparations().size()); ++way) {
    if (!Worth(way, known, fitted.ways)) continue;
    work.Said("Pictures from " +
              Preparations().at(static_cast<std::size_t>(way)).words + "…");
    const auto looked = Look(work, known, way, look.path(), numbers);
    if (const auto* why = std::get_if<std::string>(&looked)) return *why;
    const auto& answers = std::get<std::vector<Answer>>(looked);
    if (!reading) {
      const auto found = ReadingOf(
          answers, static_cast<int>(known.names.size()), known.picture);
      if (const auto* why = std::get_if<std::string>(&found)) {
        why_not = *why;
        continue;
      }
      reading = std::get<Reading>(found);
    }
    auto& in_pictures = things[way];
    for (const Answer& answer : answers) {
      in_pictures.push_back(
          ThingsIn(answer, *reading, known.picture, kLeastScore));
    }
    fitted.ways.push_back(WayOf(way, in_pictures, known.names));
    fitted.pictures_seen = static_cast<int>(answers.size());
  }
  if (!reading) return why_not;
  fitted.reads = InWords(*reading);
  fitted.preparation =
      std::ranges::max_element(fitted.ways, {}, &Way::sureness)->preparation;
  fitted.sure = known.preparation >= 0;

  const std::string folder =
      os::AbsolutePath(request.folder.empty() ? os::FolderOf(known.onnx) + "/" +
                                                    known.name + "-deepstream"
                                              : request.folder);
  work.Said("Writing and building what reads its boxes…");
  auto written = Written(work, known, folder, *reading);
  if (const auto* why = std::get_if<std::string>(&written)) return *why;
  auto& setup = std::get<Setup>(written);
  // In the settings file they are said from its own folder on, so that the
  // folder can move; to try them, they are said from the root.
  Setup kept = setup;
  kept.labels = os::NameOf(setup.labels);
  kept.library = os::NameOf(setup.library);
  if (os::FolderOf(folder) == os::FolderOf(known.onnx)) {
    kept.onnx = "../" + os::NameOf(known.onnx);
    if (os::FolderOf(made) == os::FolderOf(known.onnx)) {
      kept.engine = "../" + os::NameOf(made);
    }
  }
  fitted.settings = folder + "/" + known.name + ".txt";
  const std::vector<int> moments = Moments(things.at(fitted.preparation));
  for (Way& way : fitted.ways) {
    setup.preparation = kept.preparation =
        Preparations().at(static_cast<std::size_t>(way.preparation));
    way.text = SettingsText(kept);
    if (way.found.empty() && way.preparation != fitted.preparation) continue;
    work.Said("Trying them…");
    auto shown =
        Shown(work, setup, moments,
              folder + "/found-" + std::to_string(way.preparation + 1));
    if (const auto* why = std::get_if<std::string>(&shown)) return *why;
    way.pictures = std::get<std::vector<std::string>>(shown);
  }
  if (auto why = Take(fitted, fitted.preparation)) return *why;
  return fitted;
}

std::optional<std::string> Take(Fitted& fitted, int preparation) {
  const auto way =
      std::ranges::find(fitted.ways, preparation, &Way::preparation);
  if (way == fitted.ways.end()) return "It was not tried like that";
  if (auto why = os::WriteFileAtomic(fitted.settings, way->text)) return why;
  fitted.preparation = preparation;
  return std::nullopt;
}

std::string VideoOf(const model::Plan& plan) {
  for (const model::Plan::Element& e : plan.elements) {
    for (const char* property : {"uri", "uri-list", "location"}) {
      const auto it = e.props.find(property);
      if (it == e.props.end() || it->second.empty()) continue;
      const bool reads =
          std::ranges::none_of(plan.links, [&e](const model::Plan::Link& l) {
            return l.sink.element == e.name;
          });
      if (!reads) continue;  // a file that it writes
      const std::string first =
          it->second.substr(0, it->second.find_first_of(",;"));
      return property == std::string("location")
                 ? os::FileUriOf(os::AbsolutePath(it->second))
                 : first;
    }
  }
  return "";
}

std::string WithoutModel(const model::Plan& plan) {
  std::string found;
  for (const model::Plan::Element& e : plan.elements) {
    const auto settings = e.props.find(kSettingsProperty);
    if (e.factory != "nvinfer" ||
        (settings != e.props.end() && !settings->second.empty())) {
      continue;
    }
    if (!found.empty()) return "";
    found = e.name;
  }
  return found;
}

std::string PipelineOf(const std::string& settings, const std::string& video) {
  return "nvurisrcbin uri=" + Quoted(video.empty() ? StreetOf() : video) +
         " ! mux.sink_0 nvstreammux name=mux batch-size=1 width=1280 "
         "height=720 ! nvinfer config-file-path=" +
         Quoted(settings) +
         " ! nvdsosd ! nvvideoconvert ! videoconvert ! autovideosink";
}

}  // namespace gps::detector
