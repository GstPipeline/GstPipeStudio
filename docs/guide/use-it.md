# Use a pipeline in your own program

A `.conf` file is more than a drawing. As code it becomes a class that your program talks to while it plays: that is the way for most
programs. Three others follow, for a script, for GStreamer's own tools and for a program that must not see how it is made.

## Values from outside: parameters

First decide what should be changeable: the camera's address, a threshold, the output file. Click the element's box, point at the property,
press the arrow **↗** that appears beside its name, and say what it is called from outside. In the file it looks like this:

```ini
[expose:address]
target=rtspsrc_0.location
```

## As code

Open **Code** under the canvas: the pipeline is there as a Python or a C++ class, and it changes while you draw. Select a box and its
lines light up. **File > Export to Your Program** (Ctrl+E) writes it into a folder, or:

```sh
gps-ship --code python examples/network-camera-record.conf door ./door
gps-ship --code cpp examples/network-camera-record.conf door ./door
```

The code calls GStreamer and nothing of ours. The class has what your pipeline has, in its own words:

```python
from counter import Counter

counter = Counter()
counter.threshold = 0.6                              # a setting you opened: checked, and set on the element
counter.on_objects(look)                             # what the model found, picture by picture
counter.on_message("crossed", lambda s: open_door())  # what an element posts on GStreamer's bus
counter.start()
counter.recorder_split_now()                         # an element's action signal: a new file begins
picture = counter.read_preview()                     # a pad you left open: the next picture that comes out of it
cv2.imshow("preview", picture.array())               # as numpy, for OpenCV
counter.element("tracker")                           # any element itself, for all the rest of GStreamer
```

- **Settings** are the ones you chose with *Set from outside*. One that an element takes only before it starts says so when you set it late.
- **What the model found** comes with `on_objects`, when the pipeline has a DeepStream model: [an example](deepstream.md#do-something-with-what-was-found).
- **Pads you leave open** give pictures to your program (`read_…`) or take them from it (`push_…`). So do an `appsink` and an `appsrc` that
  you draw. A picture you read is your own copy: draw on it, keep it, give it to another thread. It has `data`, `format`, `width`, `height`
  and `time`, and behind a DeepStream model `objects`, what was found on it. `None` says that the pipeline has ended.
- **C++** also gets a `CMakeLists.txt` and a `main.cpp` to begin from. They are yours: they are written once.
- When you change the file by hand, it is yours: exporting there again says so and leaves it alone. Build around the class
  and you can export as often as you like.

## In a terminal or a script

```sh
gps-run examples/network-camera.conf address=rtsp://192.168.1.10/stream1
```

This is one of [the examples](install.md#the-examples); without a camera, `gps-run examples/four-in-one.conf` plays too.

Ctrl+C ends it properly: files that are being written are finished first. It says how it ended, to you in words and to a program in one line of
JSON, and its exit code says it too:

| Exit code | The pipeline |
|---|---|
| 0 | came to its end |
| 1 | failed, also when the file holds no pipeline, or was stopped: by Ctrl+C, or when the time given with `--timeout-ms` was up |
| 2 | was not played: the command is not right, the file cannot be read, or a parameter has another name |
| 3 | is not complete: an output leads nowhere |

## As an element of its own

Every `.conf` in a folder named in `GPS_PIPELINE_PATH` is a GStreamer element with the file's name. Free pads become its pads, parameters
its properties. Here is one, `grey_small`, that scales a picture down and takes the colour out. You can draw it in the window and save it, or
make it in a terminal:

```sh
gps-import --output ~/pipelines/grey_small.conf "videoscale ! video/x-raw,width=160,height=120 ! videoconvert ! videobalance saturation=0"
gps-edit edit ~/pipelines/grey_small.conf \
  '[{"op":"expose_param","name":"colour","element":"videobalance_3","property":"saturation"}]'
```

`gps-check ~/pipelines/grey_small.conf` says that it is a part, and which pads are free. Now GStreamer's own programs know it:

```sh
export GPS_PIPELINE_PATH=~/pipelines
gst-inspect-1.0 grey_small
gst-launch-1.0 videotestsrc ! grey_small colour=0.5 ! videoconvert ! autovideosink
```

So every language that has GStreamer can use it. In Python (`sudo apt install python3-gi gir1.2-gstreamer-1.0`), started in the same terminal:

```python
import gi
gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst

Gst.init(None)
pipeline = Gst.parse_launch("videotestsrc ! grey_small name=small ! videoconvert ! autovideosink")
pipeline.get_by_name("small").set_property("colour", 0.3)
pipeline.set_state(Gst.State.PLAYING)
GLib.MainLoop().run()
```

GstPipeStudio has to be installed where it runs; the window is not used. When [an element of your own](own-element.md#in-other-programs) is in
the pipeline, GStreamer has to be told where that is.

## As a library

One file that shows nothing of the pipeline, for Python, C++ and every language that can load one. Choose *Shared library* in
**File > Export to Your Program**, or:

```sh
gps-ship examples/network-camera-record.conf door_camera ./door
```

Choose a dedicated output folder. Keep the library and its `plugins/` folder together.
On the target, use the same CPU architecture and compatible GStreamer libraries.
Install the elements in `gps/dependencies.json` and supply any model files and
drivers the pipeline uses. GstPipeStudio and its window are not needed there.
Only load libraries you trust. Keep passwords out of the project before export
because the library contains the original settings.

### Try both languages without a camera

```sh
gps-import --output sample.conf "videotestsrc num-buffers=9 ! fakesink"
gps-edit edit sample.conf '[{"op":"expose_param","name":"frames","element":"videotestsrc_0","property":"num-buffers"}]'
gps-check sample.conf
gps-ship sample.conf sample ./exported
python3 exported/python/example_host.py exported/libsample.so frames=12
cmake -S exported/cpp -B host-build
cmake --build host-build -j4
./host-build/example_host exported/libsample.so
```

Both examples open the same library. They list the ports of a filter or wait
up to ten seconds for a finite pipeline to finish. The Python command changes
the frame count for this run only. The C++ example uses the original nine.
Open `exported/INTEGRATION.md` for your own port and parameter names. A program
can also read `exported/gps/manifest.json` before it loads the library.

### Python

The example uses the copy of `gps_runtime` beside it. For your own program,
run `python3 -m pip install ./exported/python` in your environment or copy
the `gps_runtime` folder beside your script. Python 3.9 or later is required.

```python
from gps_runtime import Pipeline

with Pipeline("./exported/libsample.so") as pipe:
    pipe.set_param("frames", 12)
    pipe.start()
    pipe.wait_for_eos(timeout_ms=5000)
    print(pipe.metrics())
```

For a camera, call `send_eos()` when you want to finish recording, then
`wait_for_eos()`. Stop before restarting. Keep Python controls on one thread.

### C++17

Add `add_subdirectory(exported/cpp)` to your CMake project and link
`target_link_libraries(my_app PRIVATE GpsRuntimeSdk::Runtime)`.
For the door camera exported above, use the camera address you want.

```cpp
#include "gps_runtime/pipeline.hpp"

std::string why;
auto camera = gps::runtime::Pipeline::open("./door/libdoor_camera.so", &why);
if (!camera) { std::cerr << why << "\n"; return 1; }
camera->setParam("address", "rtsp://192.168.1.10/stream1", &why);
camera->start(&why);
```

Your program does not link GStreamer or Qt. Pictures and data get in and out through free pads: `pushFrame` gives a buffer to one, and what you
hand to `setFrameCallback` is called for each that leaves. After a successful check you can export a part with free pads from the window or with
`gps-ship`. A part needs its host to supply the missing ends before it can play. When frames are given faster than they are read, `pushFrame` says so once 256 MB of them wait.

### Read a processed image

For a filter with an open input and output, start the pipeline and call
`pipe.push_frame("id_sink", image)` followed by `pipe.read_frame("id_src").numpy()`.
Replace the port names with yours. Use NumPy uint8 images and set the output
to packed BGR for OpenCV. The view is read-only. For other formats use bytes
and exact caps. In C++ enable the reader with `enableFrameReader("id_src")`
before starting. Call `readFrame("id_src", 1000)` for an owned frame.
Both readers keep only the newest frame by default.

### Name the interface and match each request

In the export dialog, give open pads names your application can keep even
when you replace the underlying elements. The names apply to this export.
The source document and the GStreamer plugin's pad names stay unchanged.
To repeat the export, pass one `--port element.pad=name` per rename.

```sh
gps-import --output filter.conf "identity"
gps-ship filter.conf preview ./exported --port identity_0.sink=image --port identity_0.src=result
```

This filter echoes its input. Run the Python example with
`PYTHONPATH=./exported/python` or use the installed SDK.

```python
from gps_runtime import Pipeline

with Pipeline("./exported/libpreview.so") as pipe:
    pipe.start()
    result = pipe.process("image", "result", b"hello",
                          caps="application/x-test", timeout_ms=1000)
    print(result.request_id, result.data, result.objects)
```

The equivalent C++ code uses an owned frame.

```cpp
#include <iostream>
#include "gps_runtime/pipeline.hpp"

int main() {
    std::string why;
    auto pipe = gps::runtime::Pipeline::open("./exported/libpreview.so", &why);
    if (!pipe || !pipe->start(&why)) { std::cerr << why; return 1; }
    gps::runtime::Frame input;
    input.data = {'h', 'e', 'l', 'l', 'o'};
    input.caps = "application/x-test";
    auto result = pipe->process("image", "result", input, 1000, &why);
    if (!result) { std::cerr << why; return 1; }
    std::cout << result->requestId << " " << result->objects.size() << "\n";
}
```

Use `process` for a dedicated one-to-one output. Keep one request in flight
and avoid other readers on that port. Each call sends a fresh marker,
independent of presentation time. A missing or ambiguous marker has ID 0.
If no matching result arrives, Python raises `TimeoutError` and C++ returns
an empty optional with an error message. A timeout does not cancel work.
For older exports check `supports_results` or `supportsResults()` and
re-export to enable matching. Existing streaming calls still work.

### Read detections without copying pixels

For a camera pipeline, expose the output carrying detector metadata as
`detections`. Start with the detector's own output before any encoder.

```python
with Pipeline("./libtraffic.so", metadata_only=True) as pipe:
    pipe.start()
    for frame in pipe.frames("detections"):
        for obj in frame.objects:
            print(obj.source_id, obj.track_id, obj.label, obj.confidence,
                  obj.class_id, obj.left, obj.top, obj.width, obj.height)
```

In C++, call `enableMetadataReader("detections")` before starting, then
`readFrame("detections", 1000)`. Both SDKs own the returned data.
For C, look up `GPS_RESULTS_SYMBOL` as `GpsGetResultsV1Fn` after opening
the v1 module. Copy any data you keep before the callback returns.

Objects come from GStreamer regions of interest or DeepStream batch metadata
when built with DeepStream headers. An empty list can also mean no metadata
reached this port. Unknown class, track and confidence values use -1.
Boxes are in pixels. Source IDs default to 0. A track ID follows an object
across frames. A request ID identifies a host input. For batches, read the
objects by source and avoid assuming that one request represents every image.

## Which one

| | Needs GstPipeStudio there | Good for |
|---|---|---|
| Code | no | most programs: it hears what was found and changes settings while it plays |
| `gps-run` | yes | trying, scripts, services |
| An element | yes | programs that use GStreamer already |
| A library | no | a product you hand over |
