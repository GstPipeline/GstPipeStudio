// tools.cc – the tools' table, a call checked against it, the schema made from
// it. See table.h.
// SPDX-License-Identifier: MIT
#include "ai/tools/tools.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "ai/tools/desk.h"
#include "ai/tools/table.h"
#include "json/json.h"

namespace gps::ai {
namespace {

using Type = Argument::Type;
using Is = json::Value::Type;

constexpr bool kRequired = true;

// ---- the schema

void TypeOf(json::Writer& w, bool text,
            bool nullable) {  // of a value that is written as text
  w.Key("type");
  if (!text) {
    w.String("string");
    return;
  }
  w.BeginArray().String("string").String("number").String("boolean");
  if (nullable) w.String("null");
  w.End();
}

void Schema(json::Writer& w, const std::vector<Argument>& arguments);

// One field of any operation, with what it means in each: no schema per
// operation, because not every client reads one.
std::vector<Argument> FieldsOfAll() {
  struct Field {
    Argument argument;
    std::vector<std::pair<std::string, std::string>>
        meanings;  // what it says, and of which operations
  };
  std::vector<Field> fields;
  Argument op{"op", Type::kText, "what to do", kRequired};
  for (const Operation& o : Operations()) {
    op.one_of.push_back(o.name);
    for (const Argument& a : o.arguments) {
      if (a.help.empty()) continue;
      auto f = std::find_if(fields.begin(), fields.end(), [&](const Field& x) {
        return x.argument.name == a.name;
      });
      if (f == fields.end()) f = fields.insert(f, {a, {}});
      auto m = std::find_if(f->meanings.begin(), f->meanings.end(),
                            [&](const auto& x) { return x.first == a.help; });
      if (m == f->meanings.end()) {
        f->meanings.emplace_back(a.help, o.name);
      } else {
        m->second += ", " + o.name;
      }
    }
  }
  std::vector<Argument> all{op};
  for (Field& f : fields) {
    f.argument.required = false;
    f.argument.help.clear();
    for (const auto& [help, names] : f.meanings) {
      f.argument.help +=
          (f.argument.help.empty() ? "" : "; ") + names + ": " + help;
    }
    all.push_back(f.argument);
  }
  return all;
}

void SchemaOf(json::Writer& w, const Argument& a) {
  w.BeginObject();
  switch (a.type) {
    case Type::kText:
      TypeOf(w, a.nullable, a.nullable);
      break;
    case Type::kNumber:
      w.Key("type").String("number");
      break;
    case Type::kFlag:
      w.Key("type").String("boolean");
      break;
    case Type::kObject:
      w.Key("type").String("object").Key("additionalProperties").BeginObject();
      TypeOf(w, true, a.nullable);
      w.End();
      break;
    case Type::kJson:
      w.Key("type").String("object");
      break;
    case Type::kList:
      w.Key("type").String("array").Key("items");
      Schema(w, FieldsOfAll());
      break;
  }
  if (!a.one_of.empty()) {
    w.Key("enum").BeginArray();
    for (const std::string& o : a.one_of) w.String(o);
    w.End();
  }
  w.Key("description").String(a.help).End();
}

void Schema(json::Writer& w, const std::vector<Argument>& arguments) {
  w.BeginObject().Key("type").String("object").Key("properties").BeginObject();
  for (const Argument& a : arguments) {
    if (a.help.empty()) continue;
    w.Key(a.name);
    SchemaOf(w, a);
  }
  w.End().Key("required").BeginArray();
  for (const Argument& a : arguments) {
    if (a.required) w.String(a.name);
  }
  w.End().End();
}

}  // namespace

// ---- the table

const std::vector<Tool>& Tools() {
  static const std::vector<Tool> kAll{
      {"get_studio_manual",
       "How a pipeline is built here: every operation of edit_pipeline, how "
       "pads are named, templates. Read it once, before you build a new one.",
       {{"topic", Type::kText,
         "another guide in place of it: element-sdk, to make an element "
         "(it leads to element-language and element-code); runtime-sdk, to "
         "make the pipeline a library",
         false, false, GuideTopics()}},
       {},
       GetStudioManual},
      {"get_pipeline_state",
       "The document (`where` it is: the studio's window, or your own): its "
       "`graph`, the `path` of its file, whether it is "
       "`modified` since, and its last `validation` (null "
       "when it changed after that).",
       {},
       {},
       GetPipelineState,
       Use::kLooks},
      {"edit_pipeline",
       "Changes the document: the operations are done in order, all of them or "
       "none. `created` lists the new elements' names.",
       {{"operations", Type::kList,
         "what to do, in order: "
         "[{\"op\":\"add_after\",\"element\":\"src_0\",\"factory\":"
         "\"queue\"}]. The manual lists all of them",
         kRequired}},
       {"changed", "change", "it"},
       EditPipeline,
       Use::kWorks},
      {"validate_pipeline",
       "Plays the pipeline for a moment and tells what GStreamer made of it: "
       "`status`, `message`, `errorElement`, `complete`, `mend` (operations "
       "for edit_pipeline that should put it right, or null), "
       "`diagnostics` (where two formats do not meet, `between` names what to "
       "put there), `pads` (for a link that works only its src pad and the "
       "caps that flowed), `missing` pads, `refused` links, and `left`: the "
       "elements no source leads to.",
       {},
       {"checked", "check", "it"},
       ValidatePipeline,
       Use::kChecks},
      {"probe_pipeline_metrics",
       "Plays the pipeline for real, files it writes included, and measures "
       "each element: buffers in and out since the start, `lostBuffers` of "
       "them a full queue threw away, and of its last moments "
       "`processingMs`, `waitingMs` (how long a buffer stays in a queue: what "
       "comes after it is slow, not the queue), `queueMs`, `pendingMs`, "
       "`ageMs` (how long ago a live source's buffer arrived), "
       "`dropRatePercent`; null is unknown. `found` counts what a model in "
       "that element sees on the last picture of each camera. `explanation` "
       "says in words what sets the pace and what would help, with `edit` "
       "ready for "
       "edit_pipeline; null when it played less than two seconds. Two good "
       "ends: `status` `eos`, it "
       "played to its end "
       "and its files are finished; `interrupted`, it still played when the "
       "time was up, and its files are cut off there.",
       {{"durationMs", Type::kNumber,
         "at most how long it plays once it has started, 200 to 60000; 3000 "
         "when "
         "not given"},
        {"overwrite", Type::kFlag,
         "true: also when a sink writes over a file that is there"}},
       {"played and measured", "play and measure", "it"},
       ProbePipelineMetrics,
       Use::kWorks},
      {"see_pipeline_picture",
       "Plays the pipeline and gives you one picture of it, to see with your "
       "own eyes what it does: is it the right way up, are the boxes there, "
       "is it black? Nothing is shown, written or sent meanwhile. Several "
       "cameras in one buffer are laid side by side.",
       {{"element", Type::kText,
         "the picture that comes out of this element; what the pipeline shows "
         "when not given"},
        {"afterMs", Type::kNumber,
         "how long after the first picture, 0 to 60000; 1000 when not given"}},
       {},
       SeePipelinePicture,
       Use::kWorks},
      {"open_pipeline",
       "Opens a .conf file in place of the document, which must have no "
       "changes that are not saved.",
       {{"path", Type::kText, "the file, a full path", kRequired}},
       {"opened", "open", "{/path}"},
       OpenPipeline,
       Use::kLooks},
      {"save_pipeline",
       "Saves the document as a .conf file; `gps-run <file>` runs it. Only "
       "when the user asked for it; otherwise offer it.",
       {{"path", Type::kText,
         "the file, a full path; when not given, the file the document is in"},
        {"overwrite", Type::kFlag,
         "true: also over another file that is there, or over what another "
         "program changed in its own since it was read"}},
       {"saved", "save", "it"},
       SavePipeline,
       Use::kWorks},
      {"inspect_media",
       "What is in a media file: each stream's caps (codec, size, frame rate) "
       "and how many `buffers` it has (of video: frames). "
       "`status` `eos`: read to its end; `interrupted`: it is longer than was "
       "read.",
       {{"path", Type::kText, "the file, a full path", kRequired}},
       {},
       InspectMedia},
      {"search_elements",
       "Finds GStreamer elements among those installed here.",
       {{"query", Type::kText,
         "what it is for, or a part of its name: `webcam`, `h264 encoder`, "
         "`tee`; an element must have every word"},
        {"role",
         Type::kText,
         "only these",
         false,
         false,
         {"source", "filter", "sink"}},
        {"caps", Type::kText,
         "only those with a pad whose caps have this text: video/x-raw, "
         "memory:NVMM"},
        {"limit", Type::kNumber,
         "how many to list, 1 to 200; 50 when not given"}},
       {},
       SearchElements},
      {"inspect_element",
       "An element's pads (name, direction, presence, caps) and properties "
       "(kind, default, min, max, values).",
       {{"factory", Type::kText, "the factory's name", kRequired}},
       {},
       InspectElement},
      {"list_templates",
       "The saved pipelines that can be put into this one: each one's "
       "`elements` and `parameters`.",
       {},
       {},
       ListTemplates},
      {"inspect_template",
       "A template's open `pads` (what it can be linked by), its `parameters` "
       "and its `graph`.",
       {{"template", Type::kText, "its name", kRequired}},
       {},
       InspectTemplate},
      {"save_template",
       "Saves the document, or some of its elements, as a template, to be put "
       "into other pipelines with "
       "edit_pipeline's add_template: leave open the pads they link, "
       "expose the properties they set. The document stays as it is and is not "
       "saved by it.",
       {{"name", Type::kText, "the template's name", kRequired},
        {"elements", Type::kText,
         "only these, with a comma between them; all when not given"},
        {"overwrite", Type::kFlag, "true: also in place of one that is there"}},
       {"saved", "save", "the template {/name}"},
       SaveTemplate,
       Use::kWorks},
      {"list_custom_plugins",
       "The custom elements made here: each one's `state` (needs-build, built, "
       "outdated, failed), whether it is `installed`, its files.",
       {},
       {},
       ListCustomPlugins},
      {"scaffold_custom_plugin",
       "Makes a custom GStreamer element from its definition, or changes the "
       "definition of one made here. get_studio_manual with topic element-sdk "
       "tells its keys.",
       {{"spec", Type::kJson,
         "the definition: {\"id\", \"longName\", \"ports\": […], "
         "\"properties\": […]}",
         kRequired}},
       {"made", "make", "the element {/spec/id}"},
       ScaffoldCustomPlugin},
      {"get_custom_plugin_code",
       "The C++ source of a custom element.",
       {{"id", Type::kText, "the element's id", kRequired}},
       {},
       GetCustomPluginCode},
      {"update_custom_plugin_code",
       "Writes the C++ source of a custom element; build it then.",
       {{"id", Type::kText, "the element's id", kRequired},
        {"source", Type::kText, "the whole file", kRequired}},
       {"wrote", "write", "the C++ of the element {/id}"},
       UpdateCustomPluginCode},
      {"get_custom_plugin_parts",
       "The C++ file of a custom element as its parts: each frozen one (the "
       "definition writes it) or a hole (yours: `includes`, `work`, "
       "`helpers`), what it is for, its text; `changed` names frozen parts "
       "changed by hand.",
       {{"id", Type::kText, "the element's id", kRequired}},
       {},
       GetCustomPluginParts},
      {"set_custom_plugin_hole",
       "Writes one hole of a custom element's C++ file (`includes`, `work`, "
       "`helpers`), the rest stays; build it then.",
       {{"id", Type::kText, "the element's id", kRequired},
        {"hole", Type::kText, "includes, work or helpers", kRequired},
        {"text", Type::kText, "the hole's lines", kRequired}},
       {"wrote", "write", "a part of the element {/id}"},
       SetCustomPluginHole},
      {"get_custom_plugin_script",
       "The script of a custom element's work, in the studio's element "
       "language, and its `problems`; `language` is `cpp` when the work is "
       "written in C++.",
       {{"id", Type::kText, "the element's id", kRequired}},
       {},
       GetCustomPluginScript},
      {"set_custom_plugin_script",
       "Writes a custom element's work from a script in the element language: "
       "checked, then its C++ goes into the `work` hole. With an error nothing "
       "is written and `problems` say where (line, column) and why.",
       {{"id", Type::kText, "the element's id", kRequired},
        {"script", Type::kText, "the whole script", kRequired}},
       {"wrote", "write", "the script of the element {/id}"},
       SetCustomPluginScript},
      {"analyze_custom_plugin",
       "The compiler checks a custom element's C++ without building it, in "
       "seconds. Each diagnostic names its `part` and, under a script, the "
       "script's line (`scriptLine`).",
       {{"id", Type::kText, "the element's id", kRequired}},
       {},
       AnalyzeCustomPlugin},
      {"build_custom_plugin",
       "Compiles a custom element and installs it: `add_element` then knows "
       "its id as a factory. When it fails, `diagnostics` "
       "lists what the compiler said. It may take a minute.",
       {{"id", Type::kText, "the element's id", kRequired}},
       {"built", "build", "the element {/id}"},
       BuildCustomPlugin},
      {"try_custom_plugin",
       "Plays an installed custom element on a moving test picture and says "
       "what it did to it: `changedPercent` of the pixels, the mean red, "
       "green and blue before and after. For a video filter, transform or "
       "source.",
       {{"id", Type::kText, "the element's id", kRequired}},
       {},
       TryCustomPlugin},
      {"write_pipeline_code",
       "Writes the document as a Python or C++ class that calls GStreamer and "
       "nothing else: its exposed settings, its elements' commands, open pads "
       "as pictures in and out, bus messages. The way into a program.",
       {{"language", Type::kText, "python or cpp", kRequired},
        {"moduleName", Type::kText, "its name: lowercase letters, digits, _",
         kRequired},
        {"outputDir", Type::kText, "the folder it goes to, a full path",
         kRequired}},
       {"wrote", "write", "the code {/moduleName}"},
       WritePipelineCode,
       Use::kWorks},
      {"export_pipeline_so",
       "Compiles the document into a shared library (.so) for Python, C++ "
       "or GStreamer, with a guide and examples beside it. "
       "Not needed to run a pipeline: save_pipeline does for that.",
       {{"moduleName", Type::kText, "its name: lowercase letters, digits, _",
         kRequired},
        {"outputDir", Type::kText, "the folder it goes to, a full path",
         kRequired},
        {"version", Type::kText, "0.1.0 when not given"},
        {"description", Type::kText, "one sentence"}},
       {"exported", "export", "the library {/moduleName}"},
       ExportPipelineSo,
       Use::kWorks},
      {"generate_host_integration_prompt",
       "The text for whoever builds the program around an exported pipeline: "
       "its parameters, its ports, how it is loaded.",
       {{"moduleName", Type::kText, "the library's name", kRequired},
        {"targetAudience", Type::kText, "who reads it"},
        {"extraNotes", Type::kText, "what else they must know"}},
       {},
       GenerateHostIntegrationPrompt,
       Use::kWorks},
  };
  return kAll;
}

// ---- what a client is told

std::string ToolList() {
  json::Writer w;
  w.BeginObject().Key("tools").BeginArray();
  for (const Tool& t : Tools()) {
    w.BeginObject()
        .Key("name")
        .String(t.name)
        .Key("description")
        .String(t.help)
        .Key("inputSchema");
    Schema(w, t.arguments);
    if (t.deed.None()) {
      w.Key("annotations")
          .BeginObject()
          .Key("readOnlyHint")
          .Boolean(true)
          .End();
    }
    w.End();
  }
  return w.End().End().str();
}

std::string FieldsFor(const std::vector<Argument>& takes) {
  std::string needed, others;
  for (const Argument& a : takes) {
    if (a.help.empty()) continue;
    std::string& to = a.required ? needed : others;
    to += (to.empty() ? "`" : ", `") + a.name + "`";
  }
  if (needed.empty() && others.empty()) return "—";
  if (others.empty()) return needed;
  return (needed.empty() ? "" : needed + "; ") + "optional " + others;
}

}  // namespace gps::ai
