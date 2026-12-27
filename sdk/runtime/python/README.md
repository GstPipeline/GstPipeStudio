# GstPipeStudio Runtime

Run a trusted GstPipeStudio shared library from Python on Linux.
Install the GStreamer runtime, the plugins listed in the export and any
required models or drivers. Use a library built for your CPU architecture.
The editor is not required.

```python
from gps_runtime import Pipeline

with Pipeline("./libsample.so") as pipe:
    print(pipe.manifest.name, pipe.parameters)
    pipe.start()
    pipe.wait_for_eos(timeout_ms=5000)
```

This example expects a finite pipeline. For a live recording, request
`pipe.send_eos()` before waiting. For NumPy images install
`gstpipestudio-runtime[video]`. See the exported INTEGRATION.md for ports.

## Match a detector result to an image

For a one-to-one filter, export its open pads as `image` and `detections`.
This example assumes the detector accepts packed BGR NumPy images and
preserves the request marker.

```python
def detect(image):
    with Pipeline("./libdetector.so", metadata_only=True) as pipe:
        pipe.start()
        result = pipe.process("image", "detections", image, timeout_ms=2000)
        return result.request_id, result.objects
```

Reuse the same open pipeline when processing a sequence. Keep the output
dedicated to `process`. A missing matching marker causes `TimeoutError`.
For a live camera, iterate over `pipe.frames("detections")` instead.
Each frame owns its detections. Use `obj.label`, `obj.confidence` and
`obj.track_id` to filter objects. Remove `metadata_only=True` to read pixels.
Check `pipe.supports_results` on a normal open before using these features
with an older library.
