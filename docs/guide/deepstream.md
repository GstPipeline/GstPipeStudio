# Work with NVIDIA DeepStream

DeepStream is NVIDIA's set of GStreamer elements for finding things in video on the graphics card. GstPipeStudio knows them as any others: it
lists them, checks them, measures them, and marks them green.

## What you need

- An NVIDIA graphics card with its driver (`nvidia-smi` shows it).
- DeepStream itself, from [NVIDIA](https://docs.nvidia.com/metropolis/deepstream/dev-guide/). GstPipeStudio does not contain it.
- A model. DeepStream comes with samples in `/opt/nvidia/deepstream/deepstream/samples`.

Is it there? `gps-inspect element nvinfer` shows the pads and properties of the element that runs a model, or says that it is not installed
and where it comes from. `gps-inspect list --domain deepstream` names all of NVIDIA's elements on this computer; some of them, such as
`nvh264enc`, are there without DeepStream.

| DeepStream | Ubuntu |
|---|---|
| 6.4 to 7.1 | 22.04 |
| 8.0 and newer | 24.04 |

## See it work first

On an empty page, **Find people and cars in a video** opens a pipeline with the detector and the street that come with DeepStream. Press
**Run**: the boxes are there. The first start takes about a minute, the next one seconds.

In a terminal, `gps-model --sample` copies that detector into a folder of yours and answers with a `gst-launch` command that plays it.

## The usual row

```
camera → decoder → nvstreammux → nvinfer → nvtracker → nvdsosd → window
```

| Element | What it does |
|---|---|
| `nvurisrcbin`, `nvv4l2decoder` | open a camera or file on the card |
| `nvmultiurisrcbin` | opens several cameras and puts their pictures into one batch; cameras come and go while it plays |
| `nvstreammux` | puts pictures of several cameras into one batch, which the model takes at once |
| `nvinfer` | finds things with a model. `config-file-path` names the model |
| `nvtracker` | follows each thing from picture to picture and numbers it |
| `nvdsanalytics` | counts who crosses a line and how many are in an area |
| `nvdsosd` | draws the boxes and names |
| `nvmultistreamtiler` | puts all cameras into one picture |
| `nvvideoconvert` | another format or size, and the way between the card's memory and the computer's |

## A model of yours

You have trained a detector and have its `.onnx`. `nvinfer` wants three things more: a file with settings, the labels, and a C++ function that
finds the boxes among the model's numbers. Drop the `.onnx` on the window, or take **Elements > Use Your Own Model**, and they are made. In a
terminal:

```sh
gps-model helmet.onnx --video file:///home/me/site.mp4
```

It lets the model look at a video, finds out where the boxes are in what it gives and how it wants its pictures, writes and builds the
rest into `helmet-deepstream/` beside the model, and shows pictures with the boxes drawn. When the file does not say how the pictures were
prepared, several ways are tried, and you choose the row that is right. All of it is yours: readable C++ and a text file to change.

A model that others published often does not say what it finds. If it was trained on COCO, as most of them were, add `--labels coco`; in the
window, press **Fill in COCO's 80**.

The first time takes minutes. When you train the model again, run it again: DeepStream goes on with the old one otherwise, and says nothing.

## The same row in the next pipeline

Most pipelines share a part that took long to get right: the model, its tracker and what draws the boxes. Keep it as one box, a *template*:

1. Select the boxes: Shift and the mouse, one by one or with a frame around them.
2. Is there a setting that differs from use to use, such as `interval`? Rest the mouse on it and press the arrow beside it first. The new
   box shows it.
3. **File > Save as Template** (Ctrl+G), and a name. It says what goes in, what comes out, and which box between them you left out.

The box stands where the others were and plays the same. Under **Your templates** in the list of elements it waits for the next pipeline.
A double click shows what is inside; **Take the Template Apart** (Ctrl+Shift+G) puts the elements back.

Files that its elements name, such as the model's, are found from every folder on this computer. A pipeline that you save keeps its
templates in `templates/` beside it, and uses those from then on: a change in the library does not reach it.

In a terminal, with `--replace` behind it when the box is to stand in this pipeline too:

```sh
gps-edit template-make examples/films/crossing.conf "find and follow" nvinfer_2 nvtracker_3 nvdsosd_4
```

## Five things to know

**The first check takes long.** `nvinfer` turns the model into one for your card (TensorRT) the first time: minutes, not seconds. A check
gives it ten. Afterwards it is kept beside the model.

**Two kinds of memory.** Pictures on the card have `memory:NVMM` in their format. An ordinary element cannot read them, and an ordinary
picture does not enter `nvinfer`. Put `nvvideoconvert` where one becomes the other.

**The model sets the pace.** When it is too slow, `interval=1` on `nvinfer` looks at every second picture only, and the tracker fills the gaps.
[Find what is slow](slow.md) shows whether that is where the time goes.

**Bring the cameras of `nvmultiurisrcbin` apart or together before `nvvideoconvert`**, with `nvstreamdemux` or `nvmultistreamtiler`. Otherwise
DeepStream 6.4 crashes when the pipeline stops, and your program with it. Check says so, and one button puts the element there. Behind
`nvstreammux` it is the way out of the card that takes no batch: DeepStream only says *Internal data stream error* then, and at the camera.

**Leave `src-crop` of `nvvideoconvert` alone unless you cut.** Set to `0:0:0:0`, its own default, it loses the place of everything
`nvinfer` found (DeepStream 6.4): labels stay, boxes do not.

## When a camera goes

One network camera that goes ends the pipeline, and with it all the others. Set `rtsp-reconnect-interval=5` on `nvmultiurisrcbin`, or on each
`nvurisrcbin`: the others play on, DeepStream asks the lost one again until it answers, and it comes back to its own place. Check says so,
with a button.

On the screen its last picture may stay, as if it still played. **Live**, `gps-run` and `gps-monitor` tell you which camera it is:

> Nothing has come from rtsp://lobby/live for 6 seconds. The other 3 cameras play on.

Your program hears of both, that it is gone and that it is back:

```python
wall.on_camera(lambda camera, plays: print(camera, "is back" if plays else "is gone"))
```

**Has each camera an end of its own**, behind `nvstreamdemux`? Then set `async=false` on every one of them. GStreamer plays nothing until each
end has its first picture, so one camera that is off when you start would keep the others dark.

**In a program written by hand** DeepStream asks nobody again unless `GLib.MainLoop().run()` runs, or `g_main_loop_run()` in C++. The class,
**Run** and `gps-run` see to that themselves.

## See what was found

Press **Run**. The box of the model says what it finds now, such as `3 × person, 1 × bag`, and **Live** says it for each camera. *nothing now*
means that the model works and nothing is on the picture. `gps-monitor` says the same in a terminal, and with `--json` it counts for a
program: `"found":[{"camera":0,"label":"person","count":3}]`.

## Do something with what was found

Your program hears it from [the class that is written for your pipeline](use-it.md#as-code). This one turns a robot to the nearest person:

```python
from robot import Robot

robot = Robot()

def look(picture):                                   # each picture of each camera
    people = [thing for thing in picture.objects if thing.label == "person"]
    if people:
        nearest = max(people, key=lambda person: person.height)
        middle = nearest.left + nearest.width / 2
        turn(middle / picture.width - 0.5)           # yours: a motor, a ROS topic, a port

robot.on_objects(look)
robot.start()
robot.wait()
```

Each thing has `label`, `id` (the same from picture to picture behind a tracker), `confidence`, `left`, `top`, `width`, `height`, `class_id`
and `details`, what further models say of it. `picture.camera` and `picture.time` say where and when. The C++ class has the same. The pipeline
waits until your function returns, so give long work to another thread.

### With the picture itself

End the pipeline with `nvvideoconvert`, `video/x-raw,format=BGR` and an `appsink`, and call that one `eye`. The class then has `read_eye`:

```python
robot.start()
for picture in iter(robot.read_eye, None):           # until it ends
    image = picture.array()                          # numpy, yours: OpenCV can draw on it
    for thing in picture.objects:                    # what was found on it, in its own pixels
        cv2.putText(image, thing.label, (thing.left, thing.top), cv2.FONT_HERSHEY_SIMPLEX, 1, (0, 255, 0))
```

Give the `appsink` `drop=true` and `max-buffers=1`: a program that is slower than the camera then gets the newest picture and holds up
nothing. Pictures that stay on the card no program can read. Check says where that is so, and one button brings them out.

### In the pipeline itself

What has to happen on the picture, before it goes on, belongs into an [element of your own](own-element.md). It reads every object with a few
lines:

```python
on frame(f):
    for o in f.objects():
        if o.label == "person" and o.confidence > 0.5:
            print("someone is at", o.left, o.top)
```

It works on pictures in the computer's memory: `nvinfer`, then `nvvideoconvert`, then yours.

You can build and try it without a model: **Build and try** pretends that two persons and a car are in the picture.

An element that only reads results needs no picture. Written in C++ for any format, it stays in the row between DeepStream's own elements,
and nothing is copied from the card.

## Whole projects

[Eyes for a robot](https://github.com/GstPipeline/GstPipeStudio/tree/main/examples/robot-eyes): a program finds people, follows one, turns
a robot to them and waits for who is lost. A click chooses someone else, and the picture comes near and goes with them. Boxes, trails,
arrows and words are drawn by the program, each on the picture it was made for.

[People on several cameras, counted](https://github.com/GstPipeline/GstPipeStudio/tree/main/examples/people-counter): DeepStream finds and
follows people and counts who crosses a line, a small element tells your Python program, and a fifth camera joins while it plays.

![Five cameras play, and the program beside them says who went in and that the room is full](../media/people-counter.webp)
