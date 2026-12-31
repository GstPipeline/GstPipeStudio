// capswords.cc – see capswords.h.
// SPDX-License-Identifier: MIT
#include "model/capswords/capswords.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace gps::model {
namespace {

std::string Trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\n");
  if (first == std::string_view::npos) return "";
  return std::string(
      text.substr(first, text.find_last_not_of(" \t\n") - first + 1));
}

// The first structure's parts: its media type, then each "name=value".
std::vector<std::string> Parts(const std::string& caps) {
  std::vector<std::string> parts(1);
  int depth = 0;
  bool quoted = false;
  for (std::size_t i = 0; i < caps.size(); ++i) {
    const char c = caps[i];
    if (quoted && c == '\\' && i + 1 < caps.size()) {
      parts.back() += c;
      parts.back() += caps[++i];
      continue;
    }
    if (c == '"') quoted = !quoted;
    if (!quoted) {
      if (std::string_view("({[<").find(c) != std::string_view::npos) ++depth;
      if (std::string_view(")}]>").find(c) != std::string_view::npos) --depth;
      if (c == ';' && depth == 0) break;
      if (c == ',' && depth == 0) {
        parts.emplace_back();
        continue;
      }
    }
    parts.back() += c;
  }
  for (std::string& p : parts) p = Trimmed(p);
  return parts;
}

// "(string)\"a b\"" -> "a b"
std::string Value(std::string text) {
  if (text.starts_with('(')) {
    const auto end = text.find(')');
    if (end != std::string::npos) text = Trimmed(text.substr(end + 1));
  }
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
    text = text.substr(1, text.size() - 2);
  }
  return text;
}

}  // namespace

std::string MediaWords(const std::string& type) {
  static const std::map<std::string, std::string> kKnown{
      {"video/x-raw", "Raw video"}, {"audio/x-raw", "Raw audio"},
      {"video/x-h264", "H.264"},    {"video/x-h265", "H.265"},
      {"video/x-av1", "AV1"},       {"video/x-vp8", "VP8"},
      {"video/x-vp9", "VP9"},       {"image/jpeg", "JPEG"},
      {"image/png", "PNG"},         {"audio/x-opus", "Opus"},
      {"audio/mpeg", "MPEG audio"}, {"text/x-raw", "Text"},
      {"application/x-rtp", "RTP"}, {"video/quicktime", "MP4 file"},
      {"video/mpegts", "MPEG-TS"},  {"video/x-matroska", "Matroska file"},
      {"audio/x-flac", "FLAC"},     {"audio/x-vorbis", "Vorbis"}};
  const auto it = kKnown.find(type);
  return it == kKnown.end() ? type : it->second;
}

namespace {

// 30000/1001 -> 29.97; 0: it is none.
double Quotient(const std::string& fraction) {
  const auto slash = fraction.find('/');
  const double over = slash == std::string::npos
                          ? 1
                          : std::strtod(fraction.c_str() + slash + 1, nullptr);
  const double rate = std::strtod(fraction.c_str(), nullptr);
  return rate <= 0 || over <= 0 ? 0 : rate / over;
}

// 30/1 -> "30", 30000/1001 -> "29.97"
std::string Rate(const std::string& fraction) {
  const double rate = Quotient(fraction);
  if (rate <= 0) return "";
  char text[32];
  std::snprintf(text, sizeof text, "%.2f", rate);
  std::string out = text;
  while (out.back() == '0') out.pop_back();
  if (out.back() == '.') out.pop_back();
  return out;
}

std::string Hertz(const std::string& rate) {
  const std::string khz = Rate(rate + "/1000");
  return khz.empty() ? "" : khz + " kHz";
}

std::string Joined(const std::string& a, const std::string& b) {
  return a + (a.empty() || b.empty() ? "" : " · ") + b;
}

// The kind of thing a media type is, and what one of them is called.
std::pair<std::string, std::string> KindOf(const std::string& type) {
  static const std::map<std::string, std::pair<std::string, std::string>>
      kKnown{
          {"video/x-raw", {"Pictures, not compressed", "picture"}},
          {"audio/x-raw", {"Sound, not compressed", "piece of sound"}},
          {"text/x-raw", {"Text", "text"}},
          {"application/x-rtp", {"Network packets (RTP)", "packet"}},
          {"application/x-rtcp", {"Network messages (RTCP)", "packet"}},
          {"video/quicktime", {"An MP4 file, piece by piece", "piece"}},
          {"video/x-matroska", {"An MKV file, piece by piece", "piece"}},
          {"video/webm", {"A WebM file, piece by piece", "piece"}},
          {"video/x-flv", {"Picture and sound together (FLV)", "piece"}},
          {"video/mpegts", {"Picture and sound together (MPEG-TS)", "piece"}},
          {"application/x-id3", {"A sound file, piece by piece", "piece"}}};
  const auto it = kKnown.find(type);
  if (it != kKnown.end()) return it->second;
  const std::string name = MediaWords(type);
  if (type.starts_with("video/") || type.starts_with("image/")) {
    return {"Pictures, compressed (" + name + ")", "picture"};
  }
  if (type.starts_with("audio/")) {
    return {"Sound, compressed (" + name + ")", "piece of sound"};
  }
  return {name, "piece"};
}

std::string Where(const std::string& memory) {
  if (memory.empty()) return "";
  if (memory == "SystemMemory") return "in the computer's memory";
  if (IsOnCard(memory)) return "on the graphics card (" + memory + ")";
  return "in " + memory + " memory";
}

std::string Memory(const std::string& features) {
  constexpr std::string_view kPrefix = "memory:";
  const auto at = features.find(kPrefix);
  if (at == std::string::npos) return "";
  const auto from = at + kPrefix.size();
  return Trimmed(features.substr(from, features.find(',', from) - from));
}

}  // namespace

CapsWords WordsOf(const std::string& caps) {
  CapsWords words;
  const std::vector<std::string> parts = Parts(caps);
  if (parts[0].empty()) return words;
  std::string type = parts[0];
  std::string memory;
  if (const auto open = type.find('('); open != std::string::npos) {
    memory = Memory(type.substr(open + 1, type.rfind(')') - open - 1));
    type = Trimmed(type.substr(0, open));
  }
  std::vector<std::pair<std::string, std::string>> fields;
  for (std::size_t i = 1; i < parts.size(); ++i) {
    const auto equals = parts[i].find('=');
    if (equals == std::string::npos) continue;
    fields.emplace_back(Trimmed(parts[i].substr(0, equals)),
                        Value(Trimmed(parts[i].substr(equals + 1))));
  }
  const auto take = [&fields](const std::string& name) {
    for (auto it = fields.begin(); it != fields.end(); ++it) {
      if (it->first != name) continue;
      std::string value = it->second;
      fields.erase(it);
      return value;
    }
    return std::string();
  };
  const auto say = [&words](const char* what, const std::string& value) {
    if (!value.empty()) words.all.emplace_back(what, value);
  };

  const std::string width = take("width");
  const std::string height = take("height");
  const std::string size = !width.empty() && !height.empty()
                               ? width + "×" + height
                           : !width.empty()  ? width + " wide"
                           : !height.empty() ? height + " high"
                                             : "";
  const std::string format = take("format");
  const bool video = !type.starts_with("audio/");
  const std::string fps = video ? Rate(take("framerate")) : "";
  const std::string hertz = video ? "" : Hertz(take("rate"));
  const std::string channels = video ? "" : take("channels");
  const std::string batch = memory == "NVMM" ? take("batch-size") : "";

  say("What", MediaWords(type));
  say("Size", size);
  say("Format", format);
  say("Frame rate", fps.empty() ? "" : fps + " fps");
  say("Sample rate", hertz);
  say("Channels", channels);
  say("Memory", memory);
  say("Batch", batch.empty() ? "" : batch + " at a time");
  words.all.insert(words.all.end(), fields.begin(), fields.end());

  const bool raw = type.ends_with("/x-raw");
  std::tie(words.kind, words.piece) = KindOf(type);
  const auto trait = [&words](const char* what, const std::string& value) {
    if (!value.empty()) words.traits.emplace_back(what, value);
  };
  trait("size", size);
  trait("format", format);
  trait("rate", fps.empty() ? hertz : fps + " fps");
  trait("channels", channels.empty()  ? ""
                    : channels == "1" ? "1 channel"
                                      : channels + " channels");
  if (!batch.empty() && batch != "1") {
    trait("batch", "in batches of " + batch);
    words.piece = "batch";
  }
  trait("place", Where(raw && memory.empty() ? "SystemMemory" : memory));
  std::vector<std::string> lines{
      raw ? "" : MediaWords(type),
      size,
      format,
      fps.empty() ? "" : fps + " fps",
      Joined(hertz, channels.empty() ? "" : channels + " ch"),
      memory.empty() || memory == "SystemMemory" ? "" : memory + " memory"};
  for (const std::string& line : lines) {
    if (!line.empty() && words.brief.size() < 4) words.brief.push_back(line);
  }
  if (words.brief.empty()) words.brief.push_back(MediaWords(type));
  return words;
}

std::string MemoryOf(const std::string& caps) {
  const std::vector<std::string> parts = Parts(caps);
  if (parts[0].empty()) return "";
  std::string type = parts[0];
  std::string memory;
  if (const auto open = type.find('('); open != std::string::npos) {
    const auto close = type.rfind(')');
    if (close != std::string::npos && close > open) {
      memory = Memory(type.substr(open + 1, close - open - 1));
    }
    type = Trimmed(type.substr(0, open));
  }
  if (!memory.empty()) return memory;
  if (type == "video/x-raw" || type == "audio/x-raw") return "SystemMemory";
  return "";
}

bool IsOnCard(const std::string& memory) {
  return memory == "NVMM" || memory == "CUDAMemory" || memory == "GLMemory" ||
         memory == "VASurface" || memory == "VAMemory" ||
         memory == "D3D11Memory";
}

std::string FieldOf(const std::string& caps, const std::string& name) {
  for (const std::string& part : Parts(caps)) {
    if (part.starts_with(name + "=")) {
      return Value(part.substr(name.size() + 1));
    }
  }
  return "";
}

double FrameRateOf(const std::string& caps) {
  return Quotient(FieldOf(caps, "framerate"));
}

}  // namespace gps::model
