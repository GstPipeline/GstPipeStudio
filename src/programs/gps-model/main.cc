// main.cc – gps-model: a detector of yours made ready for DeepStream. It reads
// arguments, asks detector.fitting and prints its answer; it holds no rule.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include "detector/fitting/fitting.h"
#include "detector/nvinfer/nvinfer.h"
#include "engine/supervisor/supervisor.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "programs/refusal/refusal.h"
#include "programs/start/start.h"
#include "wire/wire.h"

namespace {

namespace detector = gps::detector;
namespace os = gps::os;
namespace wire = gps::wire;
using gps::programs::Usage;

const char* const kHelp =
    R"(Usage: gps-model <model.onnx> [options]

Makes a detector of yours ready for NVIDIA DeepStream: it looks at the numbers
the model gives for a video, finds the boxes in them, and writes what nvinfer
needs into a folder: its settings, the labels, and the C++ function that reads
the boxes, built. Then it tries them, and shows what the model found.

--video <address>    A video with what the model finds: file:///…, rtsp://…
                     Otherwise a street that comes with DeepStream
--into <folder>      Where the files go. Otherwise <model>-deepstream, beside
                     the model
--labels <file>      The names of its classes, one in a line, when the .onnx
                     does not say them
--size <N> or <W>x<H>
                     The model's picture, when the .onnx leaves it open
--prepare <number>   How a picture is prepared for it. Otherwise it is found
                     out; look at the pictures, and give another when they are
                     wrong:
%s
The first time takes minutes: DeepStream makes the model ready for this graphics
card. It keeps that beside the model.

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 done, 1 not done, 2 wrong arguments.

Example
  gps-model helmet.onnx --video file:///home/me/site.mp4
)";

const char* const kUsage =
    "gps-model <model.onnx> [--video <address>] [--into <folder>] [--labels "
    "<file>] [--size <N>|<W>x<H>] [--prepare <number>]";
constexpr std::int64_t kForceEndMs = 5000;

std::string Help() {
  std::string ways;
  int number = 0;
  for (const detector::Preparation& way : detector::Preparations()) {
    ways += "                       " + std::to_string(++number) + "  " +
            way.words + "\n";
  }
  std::string help = kHelp;
  return help.replace(help.find("%s"), 2, ways);
}

std::vector<std::string> LinesOf(const std::string& text) {
  std::vector<std::string> lines;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::string line = text.substr(at, end - at);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) lines.push_back(line);
    at = end + 1;
  }
  return lines;
}

wire::ModelReply ReplyTo(
    const std::variant<detector::Fitted, std::string>& answer) {
  wire::ModelReply reply;
  if (const auto* why = std::get_if<std::string>(&answer)) {
    reply.status = "error";
    reply.message = *why;
    return reply;
  }
  const auto& fitted = std::get<detector::Fitted>(answer);
  reply.status = "ok";
  reply.settings = fitted.settings;
  reply.reads = fitted.reads;
  reply.pictures_seen = fitted.pictures_seen;
  for (const detector::Way& way : fitted.ways) {
    wire::ModelReply::Way tried;
    tried.number = way.preparation + 1;
    tried.words = detector::Preparations()
                      .at(static_cast<std::size_t>(way.preparation))
                      .words;
    for (const auto& found : way.found) {
      tried.found.push_back({found.name, found.times});
    }
    tried.pictures = way.pictures;
    reply.ways.push_back(tried);
  }
  reply.prepare = fitted.preparation + 1;
  reply.sure = fitted.sure;
  return reply;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, Help(), gps::gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  if (!gps::programs::StartGStreamer(&argc, &argv)) return 2;

  detector::Request request;
  for (int i = 1; i < argc; ++i) {
    const std::string word = argv[i];
    if (word.rfind("--", 0) != 0 && request.onnx.empty()) {
      request.onnx = word;
      continue;
    }
    if (i + 1 >= argc) return Usage(out, kUsage);
    const std::string value = argv[++i];
    if (word == "--video") {
      request.video = value;
    } else if (word == "--into") {
      request.folder = value;
    } else if (word == "--labels") {
      const auto text = os::ReadFile(value);
      if (!text) return Usage(out, "cannot read " + value);
      request.names = LinesOf(*text);
    } else if (word == "--size") {
      int w = 0, h = 0;
      const int read = std::sscanf(value.c_str(), "%dx%d", &w, &h);
      request.picture = {w, read == 2 ? h : w};
      if (read < 1 || w <= 0 || request.picture.height <= 0) {
        return Usage(out, kUsage);
      }
    } else if (word == "--prepare") {
      request.preparation = std::atoi(value.c_str()) - 1;
      if (request.preparation < 0 ||
          request.preparation >=
              static_cast<int>(detector::Preparations().size())) {
        return Usage(out,
                     "--prepare is one of the numbers in gps-model --help");
      }
    } else {
      return Usage(out, kUsage);
    }
  }
  if (request.onnx.empty()) return Usage(out, kUsage);

  os::CatchStopSignals(kForceEndMs);
  // DeepStream runs a stranger's model: a process of its own can crash alone.
  gps::engine::SupervisorEngine engine({os::places().worker});
  const auto answer = detector::Fit(
      engine, request, [&out](const std::string& line) { out.Log(line); },
      os::StopRequested);
  out.Line(wire::ToJson(ReplyTo(answer)));
  return std::holds_alternative<detector::Fitted>(answer) ? 0 : 1;
}
