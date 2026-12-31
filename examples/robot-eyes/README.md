# Eyes for a robot

A camera, a model and a program that decides what to do with what it sees. Six small programs, from a box around a person to an eye
that searches, follows and waits by itself. Each one plays a pipeline that was drawn in GstPipeStudio and never touches GStreamer's
plumbing: it gets the people of every picture, and says what to draw and where to look.

| Program | What you see | Lines |
|---|---|---|
| `detect.py` | A box around every person, car and bicycle, and how sure the model is | 21 |
| `track.py` | Everyone, and every vehicle, keeps a number and leaves a trail | 34 |
| `aim.py` | An arrow to the nearest one, and how far the robot has to turn | 30 |
| `pick.py` | Click on someone: the picture comes near and goes with them | 42 |
| `modes.py` | It searches, follows, and waits for who is lost, all by itself | 120 |
| `director.py` | Four cameras: the one where somebody is nearest fills the screen | 36 |

The first five play the same pipeline, `eye.conf`. `director.py` plays `wall.conf`.

## Run it

You need [NVIDIA DeepStream](../../docs/guide/deepstream.md) and an NVIDIA card. In this folder:

1. Copy the sample detector that DeepStream installed. It is prepared for your card the first time, which takes a few minutes, and
   the result is kept beside it.

   ```sh
   mkdir -p model
   cp /opt/nvidia/deepstream/deepstream/samples/models/Primary_Detector/{resnet18_trafficcamnet.etlt,labels.txt,cal_trt.bin} model/
   ```

2. Write the two pipelines as Python classes: **Code** in the window, or

   ```sh
   gps-ship eye.conf eye . --code python
   gps-ship wall.conf wall . --code python
   ```

3. Start a program with the address of your camera, or of a video file (`file:///home/me/lab.mp4`).

   ```sh
   python3 modes.py rtsp://192.168.1.10/stream
   ```

## No camera at hand?

These films may be used freely when you name who made them. Download one, and start a program with it: `file:///home/me/Downloads/<name>`.

| Film | Good for | By, licence |
|---|---|---|
| [Cyclists in Montréal](https://commons.wikimedia.org/wiki/File:Bike_Trafic_Montreal.webm) | `detect.py`: people, cars and bicycles | Gerald Fittipaldi, CC BY 2.0 |
| [A motorway from above](https://commons.wikimedia.org/wiki/File:Motorway_A40_-_on_bridge_above_the_traffic.webm) | `track.py`: every car leaves a trail | Sounds of Changes, CC BY 3.0 |
| [A marathon in Rome](https://commons.wikimedia.org/wiki/File:Rome-marathon-via-galvani-2017.webm) | `track.py`: many who cover each other | Husky, CC BY 4.0 |
| [A crossing in Singapore](https://commons.wikimedia.org/wiki/File:Scramble_Crossing_at_Robinson_Road_in_Singapore_-_September_2022.webm) | `aim.py`, `modes.py`: the camera walks through the crowd, as a robot would | Jun Jie Yam, CC BY 4.0 |
| [MEVA, security cameras of one place](https://mevadata.org/) | `director.py`, `pick.py`: several cameras at the same time | Kitware and IARPA, CC BY 4.0 |

## How a decision becomes a picture

```python
def look(picture):                              # called with every picture, before it is shown
    person = max(picture.objects, key=lambda p: p.height)
    lens.look_at(person)                        # turn and zoom towards them
    drawing = Drawing(lens)
    drawing.box(person, f"#{person.id}")
    drawing.arrow(person.left, person.top)
    eye.lens = str(lens)                        # nvvideoconvert's src-crop, changed while it plays
    eye.drawing = str(drawing)                  # rsvgoverlay's data: the drawing meets the picture it was made for
```

`eye.lens` and `eye.drawing` are two settings of the pipeline that were given a name in the window. The class `Eye` is written from the
pipeline, and written again when you change it: another camera, model or tracker, and no line of these programs changes.

`eye.left_out` is a third one: the kinds of things `nvinfer` does not tell about. The pipeline leaves out all but people, which is what a
robot follows; `detect.py` and `track.py` ask for cars and bicycles too, in one line.

`modes.py` is made of functions that say which one comes next. A mode of your own is one more function:

```python
def search(picture, drawing):
    ...
    return follow                               # found someone it is sure of
```

## The files

| File | What it is | You change |
|---|---|---|
| `eye.conf`, `wall.conf` | The pipelines. Open them in GstPipeStudio | the camera, the model, what stands between |
| `detector.txt` | The model, for DeepStream's `nvinfer` | the model, when you have a better one |
| `robot.py` | What the robot is told: degrees, in a UDP packet | this one, for your robot: ROS, a serial line, a motor |
| `drawing.py` | Boxes, trails, arrows, words | how it looks |
| `lens.py` | Turning and zooming inside the camera's picture | how calm it is, how near it comes |
| `steady.py` | Keeps who was missing for a moment only: a detector misses somebody now and then | how long a moment is |
| `window.py` | Clicks and keys in the pipeline's window | nothing |
| `play.py` | Plays until the end, Ctrl+C, or a closed window | nothing |
