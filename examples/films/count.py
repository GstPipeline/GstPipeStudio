"""Counts the cars that cross a line."""
import gi

gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst

PIPELINE = """
    nvurisrcbin uri=file:///tmp/motorway.webm
    ! mux.sink_0 nvstreammux name=mux batch-size=1 width=1280 height=720
    ! nvinfer config-file-path=../robot-eyes/detector.txt
    ! nvdsanalytics config-file=line.txt
    ! nvdsosd ! nveglglessink
"""

Gst.init(None)
pipeline = Gst.parse_launch(PIPELINE)
loop = GLib.MainLoop()


def on_message(_, message):
    if message.type == Gst.MessageType.ERROR:
        print("ERROR", message.parse_error())
        loop.quit()
    elif message.type == Gst.MessageType.EOS:
        print("done, no errors")
        loop.quit()


bus = pipeline.get_bus()
bus.add_signal_watch()
bus.connect("message", on_message)
pipeline.set_state(Gst.State.PLAYING)
loop.run()
pipeline.set_state(Gst.State.NULL)
