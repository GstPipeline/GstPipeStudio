"""What a person does in the pipeline's window. GStreamer sends clicks and keys up the pipeline, as navigation events."""
from gi.repository import Gst


def listen(screen, click=lambda x, y: None, key=lambda name: None):
    """screen is the element that shows the video. click(x, y) gets a place of the picture, key(name) "space" or "s"."""

    def hear(pad, info):
        event = info.get_event()
        if event.type == Gst.EventType.NAVIGATION:
            said = event.get_structure()
            if said.get_string("event") == "mouse-button-press":
                click(said.get_double("pointer_x")[1], said.get_double("pointer_y")[1])
            elif said.get_string("event") == "key-press":
                key(said.get_string("key"))
        return Gst.PadProbeReturn.OK

    screen.get_static_pad("sink").add_probe(Gst.PadProbeType.EVENT_UPSTREAM, hear)
