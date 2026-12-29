# demo — Compiled Pipeline Integration Guide

- **Shared Library:** `libdemo.so`
- **Version:** `0.1.0`
- **Description:** Compiled GstPipeStudio pipeline: demo

## Exposed Parameters

_None_

## Boundary Ports

_None (self-contained pipeline)_

## C++ Host Usage (`gps::runtime::Pipeline`)

```cpp
auto pipe = gps::runtime::Pipeline::open("./libdemo.so", &err);
pipe->start(&err);
pipe->waitForEos(10000, &err);
pipe->stop();
```

Build `example_host.cpp`:
```sh
g++ -std=c++17 example_host.cpp src/pipeline.cpp -Iinclude -ldl -lpthread -o example_host
./example_host ./libdemo.so
```

## Native GStreamer Plugin Usage

```sh
GST_PLUGIN_PATH=. gst-inspect-1.0 demo
GST_PLUGIN_PATH=. gst-launch-1.0 demo
```

## Host UI Team Integration Prompt

```text
Integrate the compiled GStreamer/DeepStream pipeline `libdemo.so` into our host application using `include/gps_runtime/pipeline.hpp` (class `gps::runtime::Pipeline`).
1. Load `./libdemo.so` via `gps::runtime::Pipeline::open(...)`.
2. No exposed parameters are required; call `start()`, `pause()`, `stop()`, and `metrics()`.
```

## Threads

- Every function may be called from any thread; `waitForEos` blocks only its own.
- Frame callbacks run on a GStreamer thread, the log callback on the module's own. They should return soon.
- **Do not call `stop()` or destroy the pipeline inside a callback:** it waits for that very thread. `setParam` is fine.
- A frame's `data` is valid during the callback only; copy what you keep.
- After its end (EOS or an error) a pipeline must be stopped before it is started again. Parameters and callbacks stay.
- `pushFrame` does not block: frames given faster than the pipeline takes them wait in memory.
