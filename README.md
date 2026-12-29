<p align="center"><img src="assets/logo/gstpipestudio.svg" alt="" width="84"></p>
<h1 align="center">GstPipeStudio</h1>
<p align="center"><b>GStreamer pipelines you can see.</b><br>
A desktop editor for GStreamer and NVIDIA DeepStream. It shows which link is refused and which element is slow,
says why in plain words and offers the fix.</p>
<p align="center">
<a href="https://gstpipeline.github.io/GstPipeStudio/">Website</a> ·
<a href="https://gstpipeline.github.io/GstPipeStudio/view/">Try it in your browser</a> ·
<a href="docs/guide/README.md">Guide</a> ·
<a href="examples/README.md">Examples</a> ·
<a href="https://github.com/GstPipeline/GstPipeStudio/releases/latest">Download</a>
</p>

<p align="center"><img src="docs/media/film.webp" width="960" alt="A gst-launch line is pasted. The link that GStreamer refuses is red. One click puts videoconvert there, and the pipeline plays with its numbers in every box."></p>

*A line that GStreamer refuses is pasted, mended with one click and played.*

## What it does for you

**"Internal data stream error." Where, though?** GStreamer names the element that noticed, often far from the place. GstPipeStudio checks
the pipeline after every change and names the link: *"videoscale_4 gives I420, but the link behind it asks for RGB. Put videoconvert
behind videoscale_4."* The same for data that is in the graphics card's memory and should not be. A check writes no file and sends nothing.

**It plays, but it stutters. Which element is it?** While it plays, every box shows how long it works on a picture and how many pass each
second. One sentence says which one holds the rest up.

**It works on your screen. Now it has to work in your product.** Run the file with `gps-run`, use it as a GStreamer element in any
language, or export a [library for Python and C++](#in-python-and-c) that needs no GstPipeStudio where it runs.

And when you need more:

- **Takes what you have.** Paste a `gst-launch-1.0` line and it is a drawing; copy a drawing and it is a line again.
- **Knows your elements.** Every one you have installed, [NVIDIA DeepStream](docs/guide/deepstream.md)'s and your own too.
- **Makes new ones.** [A few lines of script](docs/guide/own-element.md) become a native C++ plugin, which can read what a detector found.
- **Works with an AI.** [Claude Code, Codex and others](docs/guide/ai.md) change the pipeline in your open window; `Ctrl+Z` takes each step back.
- **Works without the window.** What it can do, a [command](docs/guide/commands.md) can do too, and answers in JSON.

## Install

Ubuntu 22.04 and 24.04, on a PC or on ARM. Take the [newest package](https://github.com/GstPipeline/GstPipeStudio/releases/latest) for yours:

```sh
sudo apt install ./GstPipeStudio-22.04-x86_64.deb
gstpipestudio
```

[Which file is mine, and how to build it yourself](docs/guide/install.md).

There is no version for Windows or macOS. The packages for ARM are tested on ARM computers, but not on a Jetson yet. No account is needed,
and the program reports nothing to anybody.

## The first minute

In the window: [your first pipeline](docs/guide/first-pipeline.md), five minutes, no camera needed. In a terminal:

```sh
gps-import --output test.conf "videotestsrc ! videoconvert ! autovideosink"
gps-check test.conf      # would it play? if not, where and why
gps-run test.conf        # play it
gps-monitor test.conf    # measure every element
```

A pipeline is a small text file, fit for git, and can stand in your README as a picture. `gps-edit picture webcam-record.conf webcam.svg`
drew this one, a webcam that is shown and recorded at once:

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
auto snap = pipe->metrics();  // what each element needs, and what is lost
```

The library needs GStreamer and the elements it uses where it runs, but not GstPipeStudio.

## Help and helping

Something does not work, or a sentence was not clear? [Tell us](https://github.com/GstPipeline/GstPipeStudio/issues/new/choose);
`gps-doctor report` writes most of the report. To change the code, begin with [CONTRIBUTING.md](CONTRIBUTING.md) and
[Working on GstPipeStudio](docs/development/README.md).

GstPipeStudio is free under the [MIT licence](LICENSE). It is a project of its own, not part of GStreamer or NVIDIA, and not
[GstPipelineStudio](https://dabrain34.pages.freedesktop.org/GstPipelineStudio), another editor for GStreamer, which also runs on Windows
and macOS.
