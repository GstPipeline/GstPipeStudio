# Make an element of your own

When no element does what you need, make one. You do not have to know C++ or how GStreamer elements are built: you say what happens to a
picture, and GstPipeStudio writes the rest.

## 1. Begin

**Elements > New Custom Element**. Give it a name, choose what kind it is, and press **Create**:

| Kind | It gets | It gives |
|---|---|---|
| Video filter | a picture | the same picture, changed |
| Audio filter | sound | the same sound, changed |
| Transform | data of any kind | the same data, or none of it |
| Source | an empty buffer | what it writes into it |
| Sink | data | nothing: it keeps or sends it |

It opens in a tab of its own.

## 2. Say what it does

There are three views of one and the same C++ file. A change in one is a change in all.

- **Script**: a small language that reads like Python:

  ```python
  on frame(f):
      for p in f.pixels():
          p.r = 0
  ```

- **Parts**: the C++ file cut into pieces. The ones that never change are locked and say what they are for; yours are open.
- **C++**: the whole file.

Mistakes are marked while you write, in words, and often with the correction to press.

## 3. Try it

**Build and try** compiles it and plays it on a moving test picture. You see before and after beside each other, and what changed:
"53% of the picture changed. On average red went from 122 to 0 (0 is none, 255 is full)."

**Use it in a pipeline** puts it between a source and a window. From now on it is in the element list like any other.

## 4. Knobs

A **property** can be changed from outside, also while it plays. At the right, beside **Definition**, press **Edit** and add one, for example
`amount` from 0 to 255, and use its name:

```python
on frame(f):
    for p in f.pixels():
        p.r = clamp(p.r + amount, 0, 255)
```

## In a terminal

`gps-element` does all of this too. A new element has a name and a kind; `gps-element --help` lists the kinds. What it does stands in a file,
here `red.txt`:

```sh
cat > red.txt <<'END'
on frame(f):
    for p in f.pixels():
        p.r = 0
END
gps-element new my_red --kind video-filter
gps-element set-script my_red red.txt
gps-element build my_red
gps-element install my_red
gps-element try my_red .
```

The last one writes the picture before and after into this folder and says what changed.

Its pads and properties stand in `plugin.json`, in the element's folder. To change them, take a copy and change that:

```sh
cp ~/.local/share/GstPipeStudio/gstpipestudio/plugins/my_red/plugin.json .
```

The property `amount` looks like this there:

```json
"properties": [{"name": "amount", "type": "Int", "default": "40", "min": "0", "max": "255"}]
```

Hand it over, then use `amount` in the script, which does not know the name before the `update`, and build it again:

```sh
gps-element update my_red plugin.json
cat > red.txt <<'END'
on frame(f):
    for p in f.pixels():
        p.r = clamp(p.r + amount, 0, 255)
END
gps-element set-script my_red red.txt
gps-element build my_red
gps-element install my_red
```

Now it is an element like any other. This shows the test picture with more red in it:

```sh
gps-import --output red.conf "videotestsrc ! videoconvert ! my_red amount=100 ! videoconvert ! autovideosink"
gps-run red.conf
```

## 5. Tell the program

An element can say something to the program that plays the pipeline: a line was crossed, a part is missing. In C++ that is one call, and
GStreamer carries it on its bus:

```cpp
post("line-crossed", "camera", G_TYPE_INT, 3, "total", G_TYPE_INT, 12);
```

Name it in `plugin.json` too, and every program knows it before the pipeline plays:

```json
"messages": [{"name": "line-crossed", "fields": ["camera", "total"]}]
```

Then [the code of your pipeline](use-it.md#as-code) has a function for it, `on_line_crossed(call)`.
[visionevents](https://github.com/GstPipeline/GstPipeStudio/tree/main/examples/people-counter/visionevents) is a whole element that does this.

## 6. Work in the graphics card

With DeepStream the pictures of all cameras lie in the card's memory, one batch in a buffer. An element can work on them there, with a CUDA
function of its own, and nothing is copied to the computer and back.

[mosaic](https://github.com/GstPipeline/GstPipeStudio/tree/main/examples/mosaic) is a whole element that does this: it makes what the detector
found unrecognisable. Take the folder as the beginning of yours:

| File | What stands in it |
|---|---|
| `mosaic.cpp` | The element. Its part `work` goes through what was found and calls `hide` for each |
| `hide.cu` | The CUDA function, which draws |
| `hide.h` | What `mosaic.cpp` calls. CUDA's compiler reads it too, so GStreamer's headers do not belong here |
| `CMakeLists.txt` | Three lines more than usual: they find `nvcc` and add `hide.cu` |

It needs the CUDA toolkit beside DeepStream. In the folder `examples` of the repository:

```
gps-element import mosaic
gps-element build mosaic
gps-element install mosaic
```

Then put `mosaic` behind `nvinfer` or `nvtracker`. `cells` says how much is still to be seen, and changes while it plays. What the detector
misses is not hidden, so choose one that knows your rooms. A Jetson keeps its pictures in another kind of memory; there the element says so
and stops.

## In other programs

The programs of GstPipeStudio find your elements by themselves. GStreamer's own do not, and neither does a pipeline that is used as
[an element of its own](use-it.md#as-an-element-of-its-own) there. Tell them where to look:

```sh
export GST_PLUGIN_PATH=~/.local/share/GstPipeStudio/gstpipestudio/plugins/.bin:$GST_PLUGIN_PATH
gst-launch-1.0 videotestsrc ! videoconvert ! my_red amount=100 ! videoconvert ! autovideosink
```

That holds for the terminal it was typed in. In that folder each element is one file, `libgstmy_red.so` for `my_red`: an ordinary GStreamer
plugin. Another computer needs only this file, in `~/.local/share/gstreamer-1.0/plugins`, where GStreamer looks by itself.

## More

- [Everything the language knows](language.md): values kept from picture to picture, functions, lists, single pixels, detected objects.
- The mouse and the keys: in C++, `onPointer` is called when somebody turns the wheel, clicks or types over the window that shows the video.
- Your elements are in `~/.local/share/GstPipeStudio/gstpipestudio/plugins`, each in a folder of its own with its source.
