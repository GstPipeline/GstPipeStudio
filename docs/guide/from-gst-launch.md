# Bring a gst-launch command, or your code

Most pipelines on the web are written as a `gst-launch-1.0` command, like this one. Paste it, and you see it as boxes.

```sh
gst-launch-1.0 v4l2src ! videoconvert ! autovideosink
```

Copy it and press **Ctrl+V** in the window, or use **File > New from gst-launch or Code**. The whole command may be copied,
with its `\` at the line ends and the name in front.

In a terminal:

```sh
gps-import --output webcam.conf "v4l2src ! videoconvert ! autovideosink"
```

No GStreamer at hand? The [viewer](https://gstpipeline.github.io/GstPipeStudio/view/) on the website draws a command in
your browser. What you type stays there.

## Your Python or C++ code

A program that hands its pipeline to `parse_launch` holds it as a string. Copy those lines, or the whole file, and press **Ctrl+V**; drop
the file on the window; or start with it: `gstpipestudio road.py`. The string is put together as your program does it, over several lines and
with the comments left out.

```python
PIPELINE = """
    nvurisrcbin uri=file:///videos/road.mp4
    ! mux.sink_0 nvstreammux name=mux batch-size=1 width=1280 height=720
    ! nvinfer config-file-path=detector.txt ! nvdsosd ! nvvideoconvert ! ximagesink
"""
```

Where your program puts a value in while it runs, its name stays: `location={path}` or `sensor-id=%d`. Write a value there. In a terminal:
`gps-import --output road.conf "$(cat road.py)"`. A pipeline that is put together element by element, with `ElementFactory.make`, cannot
be read from code.

A file and no command? Drop the file on the window. A video becomes an element that opens it, a pipeline opens in its tab, and on a box the
file becomes the one its setting names.

## A command that does not work

It opens all the same. An element this computer lacks is there as a box, and **Problems** gives the command that installs it. Where two
elements do not fit, the link is there and Problems says why, with a button for what belongs between them.

## Links that come later

`decodebin`, `rtspsrc` and the demuxers make their outputs only when data arrives: they have to look into the file or ask the camera
first. To find them, the window starts these elements for a second at most, and nothing behind them: no model loads yet. The check that
follows starts the whole pipeline, so bring only commands you trust. In a terminal the option `--probe-ms 1000` of `gps-import` looks for the
outputs in the same way. Without that, or when the file or the camera is not there, the links are taken from the
command itself; what is only a guess you are told, and the next check says when it turns out different.

## And back

Copy a box with **Ctrl+C** and paste it in your editor: it is written as the string in your program holds it, with the settings it has in
the drawing. Several boxes come with their links. In a terminal: `gps-edit part webcam.conf videoconvert_1` gives it as `code`.

**File > Copy as gst-launch** gives the command for what is on the canvas, to paste into a terminal. When it holds something private, a
camera's password for example, you are told what to take out before you show it to others. In a terminal: `gps-edit launch webcam.conf`. That
also gives the line GStreamer needs to find [elements of your own](own-element.md#in-other-programs).

## Show it to someone

**File > Copy a Link to It** makes a web address that draws the pipeline in any browser. The pipeline is in the address itself: nothing is
sent, and passwords are left out. Whoever has GstPipeStudio opens it with **File > New from gst-launch or Code**, pasting the link in
place of a command. **File > Save as Picture** draws it into a file. In a terminal: `gps-edit share webcam.conf` and `gps-edit picture webcam.conf webcam.svg`.

## Reading a command

| Written | Means |
|---|---|
| `a ! b` | what `a` gives goes into `b` |
| `videotestsrc pattern=ball` | the element with a property set |
| `video/x-raw,width=640` between two `!` | only this format may pass; here it becomes a word on the link |
| `tee name=t … t. ! b` | a second branch that begins at the element named `t` |
| `mix.sink_1` | the pad `sink_1` of the element named `mix` |
