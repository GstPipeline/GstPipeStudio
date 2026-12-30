# Find what is slow

A pipeline is as fast as its slowest part. Which part that is can be seen when it runs.

## Try it

**Help > Open an Example > Find out what is slow**, then **Run**. A Full HD picture is made into a video for the web, 30 pictures a second.
After a few seconds a sentence above the measurements says what holds everything up. On our computer:

> **vp8enc_3 cannot keep up: it needs 78 ms for each picture, so at most 13 a second get through.**

Below it stands what would help, and when one change does it, a button that makes it. `vp8enc` looks for the smallest file unless it is told
otherwise. The button sets its `deadline` to 1, plays again, and all 30 pictures get through.

In a terminal: `gps-monitor examples/find-the-slow-one.conf`, with [a copy of the examples](install.md#the-examples).

## Look at one element

Rest the mouse on a box while it plays. A card says what comes in, what goes out and what the element changed on the way, how long it works
on each picture and how much of its time that takes. An element with a thread of its own, as DeepStream's have, says how long it has each
picture: a part of that may be waiting for the next one. A queue says how long it keeps them, and a model what it finds. After a **Check**
the card says what will flow, before anything plays.

In a terminal: `gps-monitor examples/find-the-slow-one.conf --element vp8enc_3`.

## What the numbers mean

| Number | Says |
|---|---|
| **Works for** | How long the element works on one picture. At 30 pictures a second there are 33 ms for each. |
| **In**, **Out** | How many come in and go out each second. |
| **Waits for** (a queue) | How long a picture waits there. A full queue means that what comes behind it is too slow. |
| **Late by** (cameras and other live sources) | How old a picture is when it leaves the element, counted from when it came in from the camera. At the last element this is the delay you see, without what the camera and the network took before. |
| **Dropped** | Of a hundred that came, how many were thrown away because they were too late. |
| **Lost** (a queue) | How many it throws away each second because it is full. |

A dash means that this element does not say.

## What helps

**1. Let things happen at the same time.** Elements in a row share one thread until a `queue` comes. Two that need 20 ms each manage 25
pictures a second together, and 50 with a `queue` between them. Sometimes that is all it takes.

**2. Choose the faster setting.** We measured these with 720p and 1080p pictures:

| Element | Set | Then it needs |
|---|---|---|
| `x264enc` | `speed-preset=ultrafast` | about a third of the time; the video gets larger |
| `x265enc` | `speed-preset=ultrafast` | about a third |
| `vp8enc` | `deadline=1`, `cpu-used=8` | about a third |
| `vp9enc` | `cpu-used=8` with `deadline=1` | about a twentieth |
| `videoconvert`, `videoscale` | `n-threads=4` | about a third |

**3. Do less.** Scale down before you convert, convert before you encode. `videorate` in front of slow work, when five pictures a second
are enough.

**4. Use the graphics card.** `nvh264enc` and `nvh264dec` on NVIDIA, `vaapih264enc` on Intel and AMD.

## When it is late but not slow

- `latency` of `rtspsrc` and `rtpjitterbuffer` is a wait on purpose, against a network that is not even.
- `x264enc` keeps some fifty pictures back to compress better: almost two seconds. With `tune=zerolatency` each comes out at once.
- A `queue` holds up to one second, or ten megabytes. `max-size-buffers=2 leaky=downstream` keeps only the newest: right for watching, wrong for recording.
