// capswords.h – says fixed caps in a person's words.
// Secret: which of the many fields matter at a glance (the size, the format,
// the rate, whose memory), how each is written, and what kind of thing flows,
// for someone who does not know GStreamer's names.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_CAPSWORDS_CAPSWORDS_H_
#define GPS_MODEL_CAPSWORDS_CAPSWORDS_H_

#include <string>
#include <utility>
#include <vector>

namespace gps::model {

struct CapsWords {
  // At a glance, at most four short lines: "1280×720", "NV12", "30 fps",
  // "NVMM memory".
  std::vector<std::string> brief;
  // Everything: {"Size", "1280×720"}, …; a field with no name of ours has its
  // own.
  std::vector<std::pair<std::string, std::string>> all;
  // The kind of thing: "Pictures, not compressed", "Sound, compressed (Opus)",
  // "Network packets"; and what one of them is called: "picture", "packet",
  // "batch" (of several cameras' pictures).
  std::string kind;
  std::string piece;
  // What of all changes from element to element, in this order: size, format,
  // rate, channels, how many in one batch, and where they are ("on the graphics
  // card"). {"Size", "1280×720"}, …
  std::vector<std::pair<std::string, std::string>> traits;
};

// Of the caps' first structure, as GStreamer writes it
// ("video/x-raw(memory:NVMM), format=(string)NV12, …"). Nothing for "".
CapsWords WordsOf(const std::string& caps);

// What a media type is: "H.264" for video/x-h264; one with no name of ours is
// its own.
std::string MediaWords(const std::string& type);

// Which memory domain the caps' first structure lives in: "NVMM", "CUDAMemory",
// "GLMemory", "SystemMemory" (for uncompressed raw video/audio without another
// memory feature), or "" for compressed/container/empty caps.
std::string MemoryOf(const std::string& caps);
// Whether such a memory is on a graphics card: a program that reads pictures
// does not reach them there.
bool IsOnCard(const std::string& memory);

// What the caps' first structure says of one field: "high" for "profile"; ""
// when it says nothing.
std::string FieldOf(const std::string& caps, const std::string& name);

// The pictures a second the caps' first structure promises; 0: it says none.
double FrameRateOf(const std::string& caps);

}  // namespace gps::model

#endif  // GPS_MODEL_CAPSWORDS_CAPSWORDS_H_
