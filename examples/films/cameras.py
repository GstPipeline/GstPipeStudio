"""Four cameras, one model, one wall."""
import gi

gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst

PIPELINE = """
    nvmultiurisrcbin width=1280 height=720 max-batch-size=4
        uri-list=rtsp://hall/live,rtsp://lobby/live,rtsp://stop/live,rtsp://door/live
    ! nvinfer config-file-path=../robot-eyes/detector.txt
    ! nvtracker ll-lib-file=/opt/nvidia/deepstream/deepstream/lib/libnvds_nvmultiobjecttracker.so
    ! nvmultistreamtiler rows=2 columns=2 width=1280 height=720
    ! nvdsosd ! nveglglessink
"""

Gst.init(None)
pipeline = Gst.parse_launch(PIPELINE)
loop = GLib.MainLoop()


def on_message(_, message):
    if message.type == Gst.MessageType.ERROR:
        print("ERROR:", message.parse_error()[0].message)
        loop.quit()


bus = pipeline.get_bus()
bus.add_signal_watch()
bus.connect("message", on_message)
pipeline.set_state(Gst.State.PLAYING)
loop.run()
pipeline.set_state(Gst.State.NULL)
