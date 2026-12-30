# People on several cameras, counted

A whole project, small enough to read in ten minutes: DeepStream finds and follows people on up to five cameras, counts who
crosses a line and how many are in an area, and a Python program acts on it while the pipeline plays.

| File | What it is | You change |
|---|---|---|
| `people-counter.conf` | The pipeline. Open it in GstPipeStudio | the elements, how many cameras fit |
| `lines.txt` | Where to count, for DeepStream's `nvdsanalytics` | the lines and areas of your rooms |
| `detector.txt` | The model, for DeepStream's `nvinfer` | the model, when you have a better one |
| `visionevents/` | An element of its own: it tells the program what was counted | nothing, or what is told |
| `app.py` | The product around the pipeline | everything |

## Run it

You need [NVIDIA DeepStream](../../docs/guide/deepstream.md) and an NVIDIA card. In this folder:

1. Copy the sample detector that DeepStream installed. It is prepared for your card the first time, which takes a few minutes, and
   the result is kept beside it.

   ```sh
   mkdir -p model
   cp /opt/nvidia/deepstream/deepstream/samples/models/Primary_Detector/{resnet18_trafficcamnet.etlt,labels.txt,cal_trt.bin} model/
   ```

2. Build the element.

   ```sh
   gps-element import visionevents && gps-element build visionevents && gps-element install visionevents
   ```

3. Write the pipeline as a Python class: **Code** in the window, or

   ```sh
   gps-ship people-counter.conf people_counter . --code python
   ```

4. Start it with the addresses of your cameras, or of video files (`file:///home/me/lab.mp4`).

   ```sh
   python3 app.py rtsp://192.168.1.10/stream rtsp://192.168.1.11/stream
   ```

## What your program can do while it plays

Everything here is DeepStream's and GStreamer's own; the class only gives it a name.

```python
pipeline.on_line_crossed(call)        # visionevents posts it on GStreamer's bus
pipeline.on_area_count(call)
pipeline.on_objects(call)             # every person on every picture: where, and which number
pipeline.add_camera("door", address)  # nvmultiurisrcbin's own web server takes it; a sixth camera is refused
pipeline.remove_camera("door", address)
pipeline.settle = 3                   # a setting that changes live
pipeline.element("detector")          # the GStreamer element itself, for all the rest
```

In the window the same list stands beside the code. Choose room for six cameras there, and the list says six.
