// fitting.h – a detector's .onnx file made ready for DeepStream, by trying it.
// Secret: the steps: what is written and built to look at its numbers, on how
// many pictures of which video it is tried, how the right preparation of a
// picture is told from the wrong ones, which pictures show what it found, and
// the pipelines it is tried and shown in.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_FITTING_FITTING_H_
#define GPS_DETECTOR_FITTING_FITTING_H_

#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "detector/reading/reading.h"
#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::detector {

// What the file says of its model. What is empty, a person has to say.
struct Told {
  Size picture{};
  std::vector<std::string> names{};  // of its classes
};
std::variant<Told, std::string> Ask(const std::string& onnx);  // or why it is
                                                               // of no use
// Why no model can be made ready on this computer, or nullopt.
std::optional<std::string> WhyNotHere();

struct Request {
  std::string onnx;      // the file
  std::string folder{};  // for what is made; "": beside the file
  std::string video{};   // an address, where it has something to find;
                         // "": a street that comes with DeepStream
  std::vector<std::string> names{};  // of its classes; none: as the file says
  Size picture{};                    // of the model; 0: as the file says
  int preparation = -1;              // of Preparations(); -1: found out
};

struct Way {  // it looked at pictures prepared like this
  int preparation = 0;
  double sureness = 0;  // of all it found, added up
  struct Found {
    std::string name;
    int times = 0;
    bool operator==(const Found&) const = default;
  };
  std::vector<Found> found{};           // the most first
  std::vector<std::string> pictures{};  // files: what it found, drawn; the same
                                        // moments in every way
  std::string text{};                   // of the settings file, for this way
};
// "187 × car, 97 × person and 3 kinds more", or "nothing".
std::string InWords(const std::vector<Way::Found>& found);

struct Fitted {
  std::string settings;  // nvinfer's config-file-path
  std::string reads;     // what the model gives, in words
  int pictures_seen = 0;
  std::vector<Way> ways{};
  int preparation = 0;  // the one that was taken
  bool sure = false;  // that it is the right one: it was asked for, or the file
                      // says who wrote it. Else a person sees it in the
                      // pictures at once
};

// Blocks, minutes at the first time; say hears what it does, stop is asked all
// the while. Both may be empty. The string says why it cannot be done, or what
// has to be known first.
std::variant<Fitted, std::string> Fit(
    engine::Runner& engine, const Request& request,
    const std::function<void(const std::string&)>& say,
    const std::function<bool()>& stop);

// Takes this one of its ways: the settings file says so then. Why it could not
// be written, or nullopt.
std::optional<std::string> Take(Fitted& fitted, int preparation);

// The address of what a pipeline plays, to try a model on; "": it says none.
std::string VideoOf(const model::Plan& plan);
// Its one nvinfer that has no settings file yet, or "".
std::string WithoutModel(const model::Plan& plan);
// A small pipeline, as a gst-launch line, that shows on the screen what the
// model finds in the video; "": in a street that comes with DeepStream.
std::string PipelineOf(const std::string& settings, const std::string& video);

}  // namespace gps::detector

#endif  // GPS_DETECTOR_FITTING_FITTING_H_
