<p align="center"><img src="assets/logo/gstpipestudio.svg" alt="" width="84"></p>
<h1 align="center">GstPipeStudio</h1>
<p align="center"><b>GStreamer pipelines you can see.</b><br>
Build, debug and measure real-time GStreamer and NVIDIA DeepStream pipelines — then ship them as a Python or C++ library. Local, offline, no account.</p>
<p align="center">
<a href="https://gstpipeline.github.io/GstPipeStudio/">Website</a> ·
<a href="https://gstpipeline.github.io/GstPipeStudio/view/">Try the viewer</a> ·
<a href="docs/guide/README.md">Guide</a> ·
<a href="examples/README.md">Examples</a> ·
<a href="https://github.com/GstPipeline/GstPipeStudio/releases/latest">Download</a>
</p>

<p align="center"><img src="docs/media/film.webp" width="960" alt="A gst-launch line is pasted. The link that GStreamer refuses is red. One click puts videoconvert there, and the pipeline plays with its numbers in every box."></p>

*A line that GStreamer refuses is pasted, mended with one click and played.*

## What it does for you

- **Says where it does not fit.** After every change the pipeline is checked unseen in a separate worker process, so a crashing plugin
  never takes the window down and file or network sinks are never written. GStreamer's "Internal data stream error" becomes
  *"videoscale_4 gives I420, but the link behind it asks for RGB. Put videoconvert behind videoscale_4"*, and the same for GPU/CPU
  memory mismatches (`memory:NVMM`).
- **Finds the slow element.** While it plays, every box shows how long it works on a picture, live latency and queue drops, with one
  sentence naming the bottleneck.
- **Takes what you have.** Paste a `gst-launch-1.0` line and it is a drawing; copy a drawing and it is a line again.
- **Ships it.** Run the file with `gps-run`, use it as a GStreamer element in any language, or export a [shared library for Python and C++](docs/guide/use-it.md#as-a-library)
  with named ports (`--port`), request-matched `process()` calls, zero-copy AI detections (`metadata_only`), and live `metrics()`.
- **Makes elements without C++.** Blocks or a few lines of script compile into a native C++ GStreamer plugin (`.so`) with no GObject
  boilerplate — including reading detected objects and tracker IDs (`f.objects()` from DeepStream `NvDsBatchMeta` or standard GStreamer
  ROI metadata).
- **Works with an AI.** Claude Code, Codex and other MCP clients edit the pipeline in your open window (every step undoable with
  `Ctrl+Z`), scaffold and compile custom elements, validate with real GStreamer, and read live metrics.

It knows every element you have installed, including [NVIDIA DeepStream](docs/guide/deepstream.md). Whatever the window can do, a
[command](docs/guide/commands.md) can do as well.

## Install

Ubuntu 22.04 and 24.04, on a PC or on ARM. Take the [newest package](https://github.com/GstPipeline/GstPipeStudio/releases/latest) for yours:

```sh
sudo apt install ./GstPipeStudio-22.04-x86_64.deb
gstpipestudio
```

[Which file is mine, and how to build it yourself](docs/guide/install.md). All you read here is about version 1.0; an older package lacks
most of these commands. There is no version for Windows or macOS.

## The first minute

In the window: [your first pipeline](docs/guide/first-pipeline.md), five minutes, no camera needed. In a terminal:

```sh
gps-import --output test.conf "videotestsrc ! videoconvert ! autovideosink"
gps-check test.conf      # would it play? if not, where and why
gps-run test.conf        # play it
gps-monitor test.conf    # measure every element
```

Your pipeline can stand in your README too: `gps-edit picture webcam-record.conf webcam.svg` drew this one, a webcam that is shown
and recorded at once.

<p align="center"><img src="docs/media/pipeline.svg" alt="A webcam that is shown and recorded at once, as a pipeline"></p>

## In Python and C++

Turn any `.conf` into a standalone shared library with stable port names ([all export and runtime options](docs/guide/use-it.md#as-a-library)):

```sh
gps-ship detector.conf detector ./exported \
  --port videoconvert_0.sink=image --port nvinfer_0.src=detections
```

**Python** (NumPy / OpenCV frames, correlated `process()`, zero-copy detection metadata):

```python
from gps_runtime import Pipeline

with Pipeline("./exported/libdetector.so", metadata_only=True) as pipe:
    pipe.start()
    result = pipe.process("image", "detections", image, timeout_ms=2000)
    for obj in result.objects:
        print(obj.label, obj.confidence, obj.track_id)
    print(pipe.metrics())
```

**C++17** (links neither GStreamer nor Qt, versioned C ABI):

```cpp
#include "gps_runtime/pipeline.hpp"

std::string why;
auto pipe = gps::runtime::Pipeline::open("./exported/libdetector.so", &why);
pipe->enableMetadataReader("detections");
pipe->start(&why);
auto result = pipe->process("image", "detections", input, 2000, &why);
auto snap = pipe->metrics(); // per-element processingMs, ageMs, queueMs, dropRatePercent
```

Neither host app needs GstPipeStudio installed where it runs, and both run on Ubuntu PCs or ARM (`aarch64` / Jetson).

## Help and helping

Something does not work, or a sentence was not clear? [Tell us](https://github.com/GstPipeline/GstPipeStudio/issues/new/choose);
`gps-doctor report` writes most of the report. To change the code, begin with [CONTRIBUTING.md](CONTRIBUTING.md) and
[Working on GstPipeStudio](docs/development/README.md).

GstPipeStudio is free under the [MIT licence](LICENSE). It is a project of its own, not part of GStreamer or NVIDIA.
