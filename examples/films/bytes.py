"""Asks for the picture and gets 64 bytes: it is still in the graphics card."""
import gi
gi.require_version("Gst", "1.0")
from gi.repository import Gst

Gst.init()
pipeline = Gst.parse_launch(open("trucks.gst").read())
pipeline.set_state(Gst.State.PLAYING)
eye = pipeline.get_by_name("eye")

while sample := eye.emit("pull-sample"):
    picture = sample.get_buffer()
    print(picture.get_size(), "bytes")
