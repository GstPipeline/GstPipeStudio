# What the films use

The scripts, pipelines and recordings of the films on the [first page](https://gstpipeline.github.io/GstPipeStudio/), to run, to break
and to change. Each begins as the film does: with something that does not work.

| Film | Begin with | What happens | What the film does then |
|---|---|---|---|
| One camera dies, and all four stop | `cameras.py` | Switch one camera off: every picture stops | **Set rtsp-reconnect-interval to 5**, **Export** as `wall`, run `gone.py` |
| No error, and nothing there | `count.py` | Cars cross the line, `cars=0` | **Put nvtracker behind nvinfer**, copy that box, paste it into the script |
| A photo of every truck | `bytes.py` | The picture has 64 bytes | **Put nvvideoconvert behind queue**, **Export** as `trucks`, run `photos.py` |
| Nobody agreed to be in my video | `crossing.conf` | Everybody is found, nobody is hidden | An element of seven lines, behind `nvtracker` |
| Why does it find nobody? | `upside-down.conf` | An empty street, says the detector | The question goes to Claude Code |

A script's pipeline goes into GstPipeStudio with copy and paste, or drop the whole file on the window.

## Before the first run

You need [NVIDIA DeepStream](../../docs/guide/deepstream.md) and an NVIDIA card. The detector is the one of
[Eyes for a robot](../robot-eyes/README.md): do step 1 there, then work in this folder. `photos.py` also needs OpenCV
(`sudo apt install python3-opencv`).

The recordings are looked for in `/tmp`:

```sh
curl -L -o /tmp/motorway.webm "https://commons.wikimedia.org/wiki/Special:FilePath/Motorway_A40_-_on_bridge_above_the_traffic.webm"
curl -L -o /tmp/singapore.webm "https://commons.wikimedia.org/wiki/Special:FilePath/Scramble_Crossing_at_Robinson_Road_in_Singapore_-_September_2022.webm"
```

`cameras.py` wants four network cameras: put the addresses of yours in. For `upside-down.conf` turn any recording with people over:

```sh
ffmpeg -i street.mp4 -vf hflip,vflip /tmp/upside-down.mp4
```

## The element of seven lines

**Elements > New Custom Element…**, a video filter, and as its script:

```python
on frame(f):
    for o in f.objects():
        if o.label == "person":
            for p in o.pixels():
                p.r = 0
                p.g = 0
                p.b = 0
```

It hides whom the detector finds. Whom the detector misses stays visible: for privacy that matters, choose the model for it and measure.

## Who made the recordings

| Recording | By | Licence |
|---|---|---|
| [A motorway from above](https://commons.wikimedia.org/wiki/File:Motorway_A40_-_on_bridge_above_the_traffic.webm) | Kathinka Engels / Sounds of Changes | CC BY 3.0 |
| [A crossing in Singapore](https://commons.wikimedia.org/wiki/File:Scramble_Crossing_at_Robinson_Road_in_Singapore_-_September_2022.webm) | Jun Jie Yam | CC BY 4.0 |
| [The four cameras, and the one upside down](https://mevadata.org/) | Kitware and IARPA (MEVA) | CC BY 4.0 |
