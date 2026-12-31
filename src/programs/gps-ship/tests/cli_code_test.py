#!/usr/bin/env python3
"""gps-ship --code: the class it writes is run as a program of its own, in Python and in C++, with nothing of ours beside
it: it plays to the end, its settings, commands, pictures and messages work, and somebody's change is never written over.
argv: bin/, make_fixtures.sh."""
import json
import os
import shutil
import subprocess
import sys

from clitest import *

HAS_GI = subprocess.run([sys.executable, "-c", "import gi; gi.require_version('Gst', '1.0'); from gi.repository import Gst"],
                        capture_output=True).returncode == 0
KEEP = """# Two ways out of one picture.
[gstpipestudio]
version=1
name=camera
complete=true
[element:source]
factory=videotestsrc
prop.num-buffers=40
prop.is-live=true
[element:t]
factory=tee
[element:small]
factory=videoscale
[element:q1]
factory=queue
[element:look]
factory=videoconvert
[element:q2]
factory=queue
[element:mix]
factory=compositor
[element:enc]
factory=jpegenc
[element:files]
factory=splitmuxsink
prop.muxer-factory=matroskamux
prop.location=@OUT@/part%02d.mkv
[link:1]
src=source
srcpad=src
sink=t
sinkpad=sink
[link:2]
src=t
srcpad=src_%u#0
sink=q1
sinkpad=sink
[link:3]
src=q1
srcpad=src
sink=small
sinkpad=sink
[link:4]
src=small
srcpad=src
sink=look
sinkpad=sink
caps=video/x-raw,width=65,height=48
[link:5]
src=t
srcpad=src_%u#1
sink=q2
sinkpad=sink
[link:6]
src=q2
srcpad=src
sink=mix
sinkpad=sink_%u
padprop.xpos=8
[link:7]
src=mix
srcpad=src
sink=enc
sinkpad=sink
[link:8]
src=enc
srcpad=src
sink=files
sinkpad=video
[expose:pattern]
target=source.pattern
[expose:quality]
target=enc.quality
[expose:frames]
target=source.num-buffers
"""


def code(t, conf, name, folder, language, *more):
    return t.json("gps-ship", conf, name, folder, "--code", language, *more)


def main():
    t = Tools(sys.argv[1], sys.argv[2])
    out = t.path("out")
    os.makedirs(out)
    with open(t.path("camera.conf"), "w") as f:
        f.write(KEEP.replace("@OUT@", out))

    # ---- Python
    app = t.path("app")
    code_, reply, _ = code(t, t.path("camera.conf"), "door", app, "python", "--port", "look.src=picture")
    check_eq((code_, reply["status"], reply["message"]), (0, "ok", ""), "door.py")
    check_eq((reply["name"], reply["files"]), ("Door", [os.path.join(app, "door.py")]), "its class and file")
    with open(os.path.join(app, "door.py")) as f:
        text = f.read()
    check("gps_runtime" not in text, "it needs nothing of ours")
    use = f"""
import door
p = door.Door()
assert p.pattern == 0, p.pattern
p.pattern = "ball"
assert int(p.pattern) == 18, p.pattern
p.quality = 40
heard = []
def broken(fields): raise ValueError("a mistake of yours")
p.on_message("splitmuxsink-fragment-closed", broken)
p.on_message("splitmuxsink-fragment-closed", heard.append)
made = []
p.on_files_muxer_added(lambda muxer: made.append(muxer.get_factory().get_name()))
p.start()
first = p.read_picture()
assert (first.width, first.height, first.format, first.time >= 0) == (65, 48, "BGR", True), first.caps
image = first.array()
assert image.shape == (48, 65, 3), image.shape  # 65 wide: each row has a byte more
image[:] = 0  # it is the program's to draw on
assert not hasattr(first, "objects"), "no model, nothing found"
p.files_split_now()
n = 1
while p.read_picture(): n += 1
assert p.read_picture(0.01) is None, "after the end"
assert p.wait(20)
p.stop()
assert 20 <= n <= 40, n
assert len(heard) == 2 and heard[0]["location"].endswith("part00.mkv"), heard
assert made and set(made) == {{"matroskamux"}}, made
print("fine", n)
"""
    if HAS_GI:
        r = subprocess.run([sys.executable, "-c", use], cwd=app, capture_output=True, text=True, timeout=60)
        check(r.returncode == 0 and "fine" in r.stdout, "the Python class: " + r.stdout + r.stderr[-1500:])
        check_eq(r.stderr.count("ValueError: a mistake of yours"), 2, "a mistake in your function is told, and the next message is heard")
        check_eq(sorted(os.listdir(out)), ["part00.mkv", "part01.mkv"], "the command cut the recording in two")
    else:
        print("no GStreamer for Python here: the class is only compiled")
        compile(text, "door.py", "exec")

    # What is not changed is written again; what somebody changed stays.
    check_eq(code(t, t.path("camera.conf"), "door", app, "python")[0], 0, "again")
    with open(os.path.join(app, "door.py"), "a") as f:
        f.write("# mine\n")
    code_, reply, _ = code(t, t.path("camera.conf"), "door", app, "python")
    check(code_ == 1 and "has been changed" in reply["message"], "a changed file: " + json.dumps(reply))
    with open(os.path.join(app, "door.py")) as f:
        check(f.read().endswith("# mine\n"), "it is as somebody left it")

    # ---- C++
    host = t.path("host")
    code_, reply, _ = code(t, t.path("camera.conf"), "door", host, "cpp", "--port", "look.src=picture")
    check_eq((code_, reply["message"]), (0, ""), "door.hpp")
    check_eq([os.path.basename(p) for p in reply["files"]], ["door.hpp", "main.cpp", "CMakeLists.txt"], "its files")
    with open(os.path.join(host, "main.cpp"), "w") as f:
        f.write(r"""#include <atomic>
#include <iostream>
#include "door.hpp"
int main() {
  Door p;
  p.set_pattern("ball");
  p.set_quality(40);
  if (p.quality() != 40) return 2;
  std::atomic<int> heard{0};
  p.on_message("splitmuxsink-fragment-closed", [&](const GstStructure* s) { heard += gst_structure_has_field(s, "location"); });
  std::atomic<int> made{0};
  void (*count)(GstElement*, GstElement*, gpointer) = [](GstElement*, GstElement*, gpointer into) { ++*static_cast<std::atomic<int>*>(into); };
  p.on_files_muxer_added(G_CALLBACK(count), &made);
  p.start();
  int n = 0;
  while (const auto picture = p.read_picture()) {
    if (n++ == 0) p.files_split_now();
    if (picture->width != 65 || picture->stride != 196 || picture->format != "BGR" || picture->data.size() != 196 * 48) return 4;
  }
  if (p.read_picture(0.01)) return 5;
  p.wait();
  p.stop();
  std::cout << "fine " << n << " " << heard << std::endl;
  return n >= 20 && heard == 2 && made >= 1 ? 0 : 3;
}
""")
    shutil.rmtree(out)
    os.makedirs(out)
    check_eq(code(t, t.path("camera.conf"), "door", host, "cpp", "--port", "look.src=picture")[1]["files"],
             [os.path.join(host, "door.hpp")], "your own files are left alone")
    build = os.path.join(host, "build")
    for step in (["cmake", "-S", host, "-B", build, "-DCMAKE_CXX_FLAGS=-Wall -Wextra -Werror"], ["cmake", "--build", build],
                 [os.path.join(build, "door")]):
        r = subprocess.run(step, capture_output=True, text=True, timeout=120)
        check(r.returncode == 0, " ".join(step[:2]) + ": " + (r.stdout + r.stderr)[-1500:])
        if r.returncode:
            break
    check_eq(sorted(os.listdir(out)), ["part00.mkv", "part01.mkv"], "the command cut the recording in two, in C++")

    # What goes wrong while the file is being finished is told by stop(), once: here the disk is full.
    with open(t.path("full.conf"), "w") as f:
        f.write("""[gstpipestudio]
version=1
[element:source]
factory=videotestsrc
prop.is-live=true
[element:file]
factory=filesink
prop.location=/dev/full
[link:1]
src=source
srcpad=src
sink=file
sinkpad=sink
caps=video/x-raw,width=16,height=16
""")
    full = t.path("full")
    for language in ("python", "cpp"):
        check_eq(code(t, t.path("full.conf"), "full", os.path.join(full, language), language)[0], 0, f"full in {language}")
    if HAS_GI:
        r = subprocess.run([sys.executable, "-c", "import time, full; p = full.Full(); p.start(); time.sleep(0.5)\n"
                            "try: p.stop()\nexcept RuntimeError as e: print(e)\np.stop()"],
                           cwd=os.path.join(full, "python"), capture_output=True, text=True, timeout=60)
        check(r.returncode == 0 and r.stdout.startswith("file: "), "stop() tells that the file is not whole: " + r.stdout + r.stderr[-900:])
    with open(os.path.join(full, "cpp", "main.cpp"), "w") as f:
        f.write("""#include <chrono>
#include <iostream>
#include <thread>
#include "full.hpp"
int main() {
  Full p;
  p.start();
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  try { p.stop(); } catch (const std::exception& e) { std::cout << e.what() << std::endl; }
  p.stop();
}
""")
    build = os.path.join(full, "build")
    for step in (["cmake", "-S", os.path.join(full, "cpp"), "-B", build], ["cmake", "--build", build], [os.path.join(build, "full")]):
        r = subprocess.run(step, capture_output=True, text=True, timeout=120)
        check(r.returncode == 0, " ".join(step[:2]) + ": " + (r.stdout + r.stderr)[-1500:])
        if r.returncode:
            break
    check(r.stdout.startswith("file: "), "stop() tells it in C++ too: " + r.stdout + r.stderr[-900:])

    # A pad that comes only when the file is read, and a file that is not there.
    with open(t.path("film.conf"), "w") as f:
        f.write(f"""[gstpipestudio]
version=1
[element:file]
factory=filesrc
prop.location={t.path("av.avi")}
[element:parts]
factory=avidemux
[element:end]
factory=fakesink
[link:1]
src=file
srcpad=src
sink=parts
sinkpad=sink
[link:2]
src=parts
srcpad=video_%u#0
sink=end
sinkpad=sink
[expose:film]
target=file.location
""")
    film = t.path("film")
    check_eq(code(t, t.path("film.conf"), "film", film, "python")[0], 0, "film.py")
    if HAS_GI:
        r = subprocess.run([sys.executable, "film.py"], cwd=film, capture_output=True, text=True, timeout=60)
        check_eq((r.returncode, r.stderr), (0, ""), "film.py plays by itself to the end")
        r = subprocess.run([sys.executable, "-c", "import film; p = film.Film(); p.film = '/none.avi'\ntry: p.start()\nexcept RuntimeError as e: print(e)"],
                           cwd=film, capture_output=True, text=True, timeout=60)
        check("file: Resource not found" in r.stdout, "it says what is wrong: " + r.stdout + r.stderr)

    # A file named without its folder lies beside the pipeline, wherever the program is started and the class was put.
    with open(t.path("film.conf")) as f:
        beside = f.read().replace(t.path("av.avi"), "av.avi")
    with open(t.path("beside.conf"), "w") as f:
        f.write(beside)
    check_eq(t.json("gps-check", t.path("beside.conf"))[0], 0, "it is checked from another folder")
    for folder in (t.path("."), t.path("away")):
        code_, reply, _ = code(t, t.path("beside.conf"), "beside", folder, "python")
        check_eq((code_, reply["message"]), (0, ""), "beside.py")
        if HAS_GI:
            r = subprocess.run([sys.executable, os.path.join(folder, "beside.py")], cwd="/", capture_output=True, text=True, timeout=60)
            check_eq((r.returncode, r.stderr), (0, ""), "it finds its file from " + folder)

    # oggmux counts its pads itself, and hangs when it is asked for one by number.
    check_eq(t.run("gps-import", "--output", t.path("sent.conf"),
                   f"audiotestsrc num-buffers=20 ! opusenc ! oggmux ! filesink location={t.path('sent.ogg')}")[0], 0, "sent.conf")
    code_, reply, _ = code(t, t.path("sent.conf"), "sent", t.path("sent"), "python")
    check_eq((code_, reply["message"]), (0, ""), "sent.py")
    if HAS_GI:
        r = subprocess.run([sys.executable, "sent.py"], cwd=t.path("sent"), capture_output=True, text=True, timeout=60)
        check_eq((r.returncode, r.stderr), (0, ""), "a muxer that takes no number for a pad")

    code_, reply, _ = code(t, t.path("film.conf"), "My-Film", film, "python")
    check(code_ == 1 and "my_film" in reply["message"], "a name that cannot be one: " + reply["message"])
    code_, _, _ = t.run("gps-ship", t.path("film.conf"), "film", film, "--code", "rust")
    check_eq(code_, 2, "a language it does not write")
    return finish("cli_code_test")


sys.exit(main())
