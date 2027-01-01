<p align="center"><img src="assets/logo/gstpipestudio.svg" alt="" width="84"></p>
<h1 align="center">GstPipeStudio</h1>
<p align="center"><b>Draw the vision pipeline. Drive it from your code.</b><br>
The desktop studio for NVIDIA DeepStream and GStreamer. Put cameras, a model and a tracker on a canvas, watch them work,
and take home a Python or C++ class that your product talks to while it plays.</p>
<p align="center">
<a href="https://github.com/GstPipeline/GstPipeStudio/releases/latest"><img src="https://img.shields.io/github/v/release/GstPipeline/GstPipeStudio?color=76b900&label=release" alt="Newest release"></a>
<a href="https://github.com/GstPipeline/GstPipeStudio/actions/workflows/check.yml"><img src="https://github.com/GstPipeline/GstPipeStudio/actions/workflows/check.yml/badge.svg?branch=main" alt="Checks"></a>
<a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-76b900" alt="MIT licence"></a>
</p>
<p align="center">
<a href="https://gstpipeline.github.io/GstPipeStudio/">Website</a> ·
<a href="https://gstpipeline.github.io/GstPipeStudio/view/">See a pipeline in your browser</a> ·
<a href="docs/guide/README.md">Guide</a> ·
<a href="examples/README.md">Examples</a> ·
<a href="https://github.com/GstPipeline/GstPipeStudio/releases/latest">Download</a>
</p>

<p align="center"><a href="https://gstpipeline.github.io/GstPipeStudio/"><img src="docs/media/film-cameras-moving.webp" width="880" alt="Four cameras of one place. One is switched off and all four pictures stop. GstPipeStudio says so before it happens; after one click the other three play on, and the program hears that the lobby is gone."></a></p>

*One camera dies, and DeepStream stops all four. The studio says so while you draw. One click later the other three play on, and your program
hears which one is gone. [The films with sound](https://gstpipeline.github.io/GstPipeStudio/), and [what they use](examples/films/README.md).
Recordings: MEVA, Kitware and IARPA, CC BY 4.0.*

## What it does for you

**Your pipeline becomes a class.** Not a command that starts and stops: it tells your program what it sees, and does what your program
asks, while it plays. Below its names are GStreamer's own signals, messages and settings, so whatever C++ could reach, you reach.

**You see the limits while you draw, not after you ship.** Beside the code stands what a program can do: which setting changes while it
plays, which one needs a new start, and how many more cameras there is room for. A camera that would take the others with it, a counter that
would stay at 0: **Check** says so, before you run anything.

**It marks the link that does not fit.** GStreamer reports many errors far from where they began. GstPipeStudio asks both ends of every
link what they accept: *"nvv4l2decoder_3 gives data in NVIDIA's memory, but ximagesink_4 takes only data in the computer's own memory. Put
nvvideoconvert between them."* One click does. While it plays, it says which element holds the others up.

**You write only the part nobody has written.** [An element of your own](docs/guide/own-element.md) begins with a few lines of script or
C++. The studio adds what every plugin has to have, on top of GStreamer's own base classes, and compiles it. Nothing is closed: the whole
C++ is yours to extend.

**An AI sees what you see.** [Claude Code, Codex and Antigravity](docs/guide/ai.md) connect with one click and work in the window in front of
you. They use the elements your computer really has, get GStreamer's own answer to every check, and look at the picture that comes out.
`Ctrl+Z` takes each step back.

Everything the window can do, a [command](docs/guide/commands.md) can do too, and it answers in JSON. A `gst-launch-1.0` line you have is a
drawing once you paste it.

## Install

One file for Ubuntu 22.04, 24.04 and 26.04:
[download it for a PC](https://github.com/GstPipeline/GstPipeStudio/releases/latest/download/GstPipeStudio-x86_64.deb)
([for ARM](https://github.com/GstPipeline/GstPipeStudio/releases/latest/download/GstPipeStudio-aarch64.deb)), then in the folder it is in:

```sh
sudo apt install ./GstPipeStudio-x86_64.deb
gstpipestudio
```

GStreamer comes with it. DeepStream's elements also need an NVIDIA card and [DeepStream](docs/guide/deepstream.md).
[More about installing, and how to build it yourself](docs/guide/install.md).

Each package is installed and used on a clean system before it is released. No account, no tracking, and it works offline.

## In Python and C++

Open **Code** under the canvas, or write the class in a terminal: `gps-ship street.conf street . --code python` (or `cpp`).

```python
from street import Street  # GstPipeStudio wrote this class

street = Street()

# It tells you what it sees, and what happens.
street.on_objects(lambda picture: robot.look_at(picture.objects))
street.on_camera(lambda camera, plays: plays or call_for_help(camera))

street.start()

# You tell it what to do, while it plays.
street.add_camera("yard", "rtsp://192.168.1.12/stream")
street.large = 2  # camera 2 fills the picture

# And you take its pictures, as numpy arrays.
while picture := street.read_eye():
    robot.show(picture.array())
```

The class calls GStreamer and nothing of ours. It can also be a [GStreamer element or a shared library](docs/guide/use-it.md).

## Where to begin

- [Your first pipeline](docs/guide/first-pipeline.md): five minutes, on any computer.
- [What the films use](examples/films/README.md): five scripts and pipelines that go wrong, to mend as the films do.
- [Eyes for a robot](examples/robot-eyes/README.md): six short programs with DeepStream that find someone, follow them and turn to them.
- [All of the guide](docs/guide/README.md)

A pipeline is a small text file, fit for git, and can stand in your README as a picture. `gps-edit picture webcam-record.conf webcam.svg`
drew this one:

<p align="center"><img src="docs/media/pipeline.svg" alt="A webcam that is shown and recorded at once, as a pipeline"></p>

## Help and helping

Something does not work, or a sentence was not clear? [Tell us](https://github.com/GstPipeline/GstPipeStudio/issues/new/choose);
`gps-doctor report` writes most of the report. To change the code, begin with [CONTRIBUTING.md](CONTRIBUTING.md) and
[Working on GstPipeStudio](docs/development/README.md).

GstPipeStudio is free under the [MIT licence](LICENSE): use it at work, change it, ship what you make with it. If it saved you an evening, a
star helps others find it, and [a sponsor](https://github.com/sponsors/mevlt01001) keeps it going.

An independent project, not affiliated with GStreamer, NVIDIA or
[GstPipelineStudio](https://dabrain34.pages.freedesktop.org/GstPipelineStudio). NVIDIA, DeepStream, GStreamer and Qt are names of their
owners, used here only to say what the studio works with.
