"""Owned results from a real shared library, including a detector's regions."""
from pathlib import Path
import sys

sys.path.insert(0, sys.argv[2])
from gps_runtime import Pipeline

with Pipeline(Path(sys.argv[1]) / "libgpspkgdetector.so") as pipe:
    pipe.start()
    caps = "video/x-raw,format=BGR,width=320,height=240,framerate=30/1"
    pixels = bytes(320 * 240 * 3)
    result = pipe.process("image", "detections", pixels, caps=caps)
    pipe.push_frame("image", pixels, caps=caps)
    streamed = pipe.read_frame("detections")

with Pipeline(Path(sys.argv[1]) / "libgpspkgdetector.so", metadata_only=True) as pipe:
    pipe.start()
    meta = pipe.process("image", "detections", pixels, caps=caps)
    assert meta.objects == result.objects and meta.data == b"" and meta.request_id == 1

assert result.request_id == 1 and streamed.request_id == 0
assert result.objects == streamed.objects
assert [o.label for o in result.objects] == ["person", "person", "car"]
person = result.objects[0]
assert person.class_id == -1 and person.track_id == 1 and person.confidence == 0.92
assert person.height == 120 and person.width == 45
