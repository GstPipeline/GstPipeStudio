# Working on GstPipeStudio

- [Architecture](architecture.md): how the program is cut into modules, and how a pipeline gets from a file to the screen.
- [Module guide](modules.md): every module, its job and what it hides.
- [Style](style.md): the C++ and the comments, and the tools that check them.

## Build and test

A C++20 compiler (GCC 11 or newer), CMake 3.16, Python 3 and GStreamer 1.20 with its development files are needed:

```sh
sudo apt install build-essential cmake pkg-config python3 libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-tools
cmake -S . -B build
cmake --build build -j4
ctest --test-dir build -j4 --output-on-failure
```

This builds every command line program into `build/bin`. The window also needs Qt 6.8 or newer, which Ubuntu 22.04 and
24.04 do not have. `scripts/setup/qt.sh` builds Qt 6.8 from its source into `~/Qt`; then name it:

```sh
scripts/setup/qt.sh
cmake -S . -B build -DCMAKE_PREFIX_PATH="$HOME/Qt/6.8.3"
cmake --build build -j4
build/bin/gstpipestudio
```

Each compiler takes up to 1.5 GB of memory: `-j4` fits a computer with 8 GB.

A module's own tests: `ctest --test-dir build -L doc.session`. The tests start the real programs and play real pipelines
with GStreamer's test sources. They never read or write your own elements, templates or projects.

## Test DeepStream on the host

Use a terminal where the host's DeepStream libraries and GStreamer plugins are available. Set `DS_ROOT` to the SDK
folder that contains `samples`, `sources` and `lib`. The default is `/opt/nvidia/deepstream/deepstream`.

```sh
gst-inspect-1.0 nvstreammux && gst-inspect-1.0 nvinfer && gst-inspect-1.0 nvv4l2decoder
cmake -S . -B build-native -DDS_ROOT="${DS_ROOT:-/opt/nvidia/deepstream/deepstream}"
cmake --build build-native -j4
ctest --test-dir build-native -j4 -L deepstream -V
```

Check that both tests ran. CTest can skip them when the host cannot load `nvstreammux`. Keep a separate build
folder for each SDK and GPU so the model cache belongs to that installation. The first run builds the model.

## The same in Docker

`docker/dev.sh` runs a command in an image that has everything, the lint tools included, as your own user:

```sh
docker/dev.sh ubuntu        # configure, build and test in build-docker-ubuntu/
docker/dev.sh ubuntu 'GPS_BUILD=build-docker-ubuntu scripts/lint.sh --all'  # then any command
docker/dev.sh deepstream    # on NVIDIA's DeepStream image, with your GPU
```

`docker/run.sh` starts the package that `scripts/make_deb.sh` made, on your own screen, without installing it. With DeepStream the card,
the cameras and the network of this computer are there too:

```sh
docker/run.sh deepstream my.conf          # the window
docker/run.sh deepstream python3 app.py   # a program of yours, from the folder you are in
```

## Before a commit

| Command | What it checks |
|---|---|
| `scripts/lint.sh` | The files you changed: format, clang-tidy, which module includes what. `--all`: every file. |
| `scripts/check_uses.py` | The modules: names, levels, no cycle, each file's first lines. `--levels` prints who uses whom. |
| `scripts/module_guide.py` | Writes the [module guide](modules.md) anew. |
| `scripts/diagrams.sh` | Draws `docs/diagrams/` anew from the code. |

The lint tools (`clang-tidy`, `clang-format`, `clang-uml`) are installed by `scripts/setup/lint_tools.sh`. CI runs all
of these.

## Make a package

```sh
CMAKE_PREFIX_PATH="$HOME/Qt/6.8.3" scripts/make_deb.sh    # build-deb/GstPipeStudio-<arch>.deb
tests/package/package_test.sh build-deb/GstPipeStudio-x86_64.deb 24.04    # install it on a clean Ubuntu and use it
```

A package fits the Ubuntu it is made on and every newer one. A release's is made on 22.04 and tried on 22.04, 24.04 and 26.04.

The package is for the Ubuntu it is made on.

## Where things are

| Folder | What is in it |
|---|---|
| `src/` | The program. A folder is a module, its tests are beside it in `tests/`. |
| `src/programs/` | One folder for each program: `gstpipestudio` (the window), `gps-check`, `gps-run`… |
| `sdk/element/` | The C++ library custom elements are written with. It knows nothing of the program. |
| `sdk/runtime/` | The C and C++ library that loads an exported pipeline in your own program. |
| `examples/` | Pipelines to open and learn from. |
| `docs/guide/` | The user's guide; the website is made from it. |
| `site/` | The website. |
| `agent_plugin/` | What an AI client is told about the program. |
| `packaging/`, `docker/`, `scripts/` | The package, the images, the tools of this page. |

## Environment variables

| Variable | What it does |
|---|---|
| `GPS_USER_DIR` | One folder for everything the programs keep, instead of your own folders. |
| `GPS_TEMPLATE_PATH` | More folders with templates, separated by `:`. |
| `GPS_PIPELINE_PATH` | Folders whose `.conf` files become GStreamer elements (`gst-launch-1.0` knows them too). |
| `GPS_MCP_AUDIT_DIR` | Where the record of what AI clients asked is written. |
| `GPS_ELEMENT_SDK_DIR`, `GPS_PACKAGE_KIT_DIR`, `GPS_AGENT_PLUGIN_DIR` | Where a program finds what it is installed with, when that is not beside it. |
