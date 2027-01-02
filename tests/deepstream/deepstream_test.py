"""The programs with NVIDIA DeepStream on a real graphics card: pipelines are imported, checked (each pad's caps looked at)
and played; a model finds cars in DeepStream's sample video, and an element written as a script reads what it found.
Usage: deepstream_test.py <bin folder> <plugin folder> <cache folder> elements|cameras|model <samples folder>
Exit: 0 passed, 1 not, 77 skipped: no DeepStream here. The first start of a model takes minutes (TensorRT makes an engine
for the card); the engine is kept in the cache folder."""
import base64
import itertools
import json
import math
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

from clitest import check, check_eq, finish

BIN, PLUGIN, CACHE, GROUP, SAMPLES = sys.argv[1:]
MOSAIC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../examples/mosaic")
SKIPPED = 77
NVMM = "video/x-raw(memory:NVMM)"
TMP = tempfile.mkdtemp(prefix="gps-ds-")
ENV = dict(os.environ, GPS_USER_DIR=os.path.join(TMP, "user"), LC_NUMERIC="C")


def with_plugin(folder, registry):
    """Keep the host's DeepStream plugins visible when testing an extra plugin."""
    path = ENV.get("GST_PLUGIN_PATH_1_0", ENV.get("GST_PLUGIN_PATH", ""))
    return dict(ENV, GST_PLUGIN_PATH_1_0=os.pathsep.join(filter(None, (folder, path))),
                GST_REGISTRY_1_0=os.path.join(TMP, registry))


# A picture in the computer's memory, brought to the card.
RAW = "videotestsrc num-buffers=30 ! video/x-raw,format=I420,width=640,height=480 ! nvvideoconvert"
TRACKER = "nvtracker ll-lib-file=/opt/nvidia/deepstream/deepstream/lib/libnvds_nvmultiobjecttracker.so"
MUX = "mux.sink_0 nvstreammux name=mux width=640 height=480 batched-push-timeout=40000"
ENCODER = f"{NVMM},format=NV12 ! nvv4l2h264enc ! h264parse"
# Where each pipeline is looked at: the caps of "<factory>.<pad>" hold these words, and not those behind a "!"; the second
# element of a factory is "<factory>2".
PIPELINES = {
    "one picture, drawn on": (
        f"{RAW} ! {MUX} batch-size=1 ! nvmultistreamtiler width=640 height=480 ! nvvideoconvert ! {NVMM},format=RGBA ! nvdsosd ! fakesink",
        {"nvstreammux.sink_0": [NVMM], "nvstreammux.src": [NVMM, "width=(int)640"], "nvmultistreamtiler.src": [NVMM, "height=(int)480"],
         "nvdsosd.sink": [NVMM, "RGBA"]}),
    "made on the card": (
        f"nvvideotestsrc num-buffers=30 ! {MUX} batch-size=1 ! fakesink",
        {"nvvideotestsrc.src": [NVMM], "nvstreammux.src": [NVMM, "width=(int)640"]}),
    "compressed and opened on the card": (
        f"{RAW} ! {ENCODER} ! nvv4l2decoder ! nvvideoconvert ! fakesink",
        {"nvv4l2h264enc.sink": [NVMM, "width=(int)640"], "nvv4l2h264enc.src": ["video/x-h264", "!NVMM"],
         "nvv4l2decoder.src": [NVMM, "NV12", "width=(int)640"]}),
    "two pictures in, two out": (
        f"{RAW} ! {MUX} batch-size=2 ! nvstreamdemux name=demux {RAW} ! mux.sink_1 "
        "demux.src_0 ! queue ! fakesink demux.src_1 ! queue ! fakesink",
        {"nvstreammux.sink_0": [NVMM], "nvstreammux.sink_1": [NVMM], "nvstreamdemux.src_0": [NVMM, "width=(int)640"],
         "nvstreamdemux.src_1": [NVMM, "width=(int)640"]}),
    "shown and compressed at once": (
        f"{RAW} ! tee name=t ! queue ! {MUX} batch-size=1 ! nvmultistreamtiler ! fakesink t. ! queue ! {ENCODER} ! fakesink",
        {"tee.src_0": [NVMM], "tee.src_1": [NVMM], "nvmultistreamtiler.src": [NVMM], "h264parse.src": ["video/x-h264"]}),
    "to the card and back": (
        "videotestsrc num-buffers=30 ! video/x-raw,format=RGBA,width=320,height=240,framerate=15/1 ! nvvideoconvert ! "
        f"{NVMM},format=NV12,width=160,height=120 ! nvvideoconvert ! video/x-raw,format=I420,width=80,height=60 ! fakesink",
        {"nvvideoconvert.sink": ["RGBA", "framerate=(fraction)15/1", "!NVMM"], "nvvideoconvert.src": [NVMM, "width=(int)160"],
         "nvvideoconvert2.src": ["I420", "width=(int)80", "!NVMM"]}),
}


def tool(name, *args, timeout=120, env=ENV):
    """(exit code, the last line of its answer, everything it printed)"""
    p = subprocess.run([os.path.join(BIN, name), *args], capture_output=True, text=True, errors="replace", env=env, timeout=timeout)
    lines = p.stdout.strip().split("\n")
    return p.returncode, json.loads(lines[-1]) if lines[-1].startswith("{") else {}, p.stdout + p.stderr


def imported(name, line, timeout_s=120):
    path = os.path.join(TMP, re.sub(r"\W+", "-", name) + ".conf")
    code, answer, said = tool("gps-import", "--output", path, "--probe-ms", "3000", line, timeout=timeout_s)
    check(code == 0, f"{name}: imported: {answer.get('message', said[-500:])}")
    return path


def factories(path):
    """{element: factory}, in the file's order; the second element of a factory is "<factory>2"."""
    with open(path) as f:
        found = re.findall(r"^\[element:(.+)\]\nfactory=(.+)$", f.read(), flags=re.M)
    seen, out = {}, {}
    for element, factory in found:
        seen[factory] = seen.get(factory, 0) + 1
        out[element] = factory + (str(seen[factory]) if seen[factory] > 1 else "")
    return out


def checked(name, path, wanted, timeout_s=60):
    code, answer, said = tool("gps-check", path, "--timeout-ms", str(timeout_s * 1000), timeout=timeout_s + 30)
    check(code == 0 and answer.get("complete"), f"{name}: checked: {answer.get('message', said[-500:])} {answer.get('refused')}")
    called = factories(path)
    pads = {f"{called[p['element']]}.{p['pad']}": p["caps"] for p in answer.get("pads", [])}
    for pad, words in wanted.items():
        for word in words:
            check((word.lstrip("!") in pads.get(pad, "")) != word.startswith("!"), f"{name}: {pad}: {word} in {pads.get(pad)!r}")


def played(name, path, *params, timeout_s=120):
    code, answer, said = tool("gps-run", path, *params, timeout=timeout_s)
    check(code == 0 and answer.get("status") == "eos", f"{name}: played: {answer.get('message', said[-500:])}")
    return said


def elements():
    for name, (line, wanted) in PIPELINES.items():
        print("--", name)
        path = imported(name, line)
        checked(name, path, wanted)
        played(name, path)

    print("-- memory of the card where only the computer's comes: refused, with the reason")
    path = imported("refused", "videotestsrc num-buffers=30 ! video/x-raw,format=NV12 ! fakesink")
    with open(path) as f:
        text = f.read()
    with open(path, "w") as f:
        f.write(text.replace("caps=video/x-raw,", f"caps={NVMM},"))
    code, answer, _ = tool("gps-check", path, "--timeout-ms", "3000")
    check(code == 0 and not answer["complete"] and "Put nvvideoconvert behind videotestsrc_0." in answer["message"],
          f"what to do is not said: {answer['message']}")
    code, answer, _ = tool("gps-run", path)
    check_eq((code, answer["status"]), (3, "refused"), "played anyway")

    print("-- what an element reads beside a picture and nobody wrote: told, and it takes no program with it")
    for name, line, words, put in (
            ("no batch", f"{RAW} ! {TRACKER} ! fakesink", "takes its pictures in batches", "nvstreammux"),
            ("no model", f"{RAW} ! {MUX} batch-size=1 ! {TRACKER} ! nvdsosd ! fakesink", "there is no model before it", "nvinfer")):
        path = imported(name, line)
        code, answer, _ = tool("gps-check", path)
        told = [d for d in answer.get("diagnostics", []) if words in d["message"]]
        check_eq((code, [d["between"] for d in told], answer["status"]), (0, [[put]], "error" if name == "no batch" else "ok"), name)
        code, answer, _ = tool("gps-run", path)
        check_eq((code, answer["status"]), (1, "error") if name == "no batch" else (0, "eos"), f"{name}: played")
    code, answer, said = tool("gps-edit", "fix", os.path.join(TMP, "no-batch.conf"))
    made = answer.get("made", [])
    check(code == 0 and any(m.startswith("Put nvstreammux behind ") for m in made), f"not mended: {said[-500:]}")
    check(not any(m.startswith("Set batch-size") for m in made), f"put in without what it needs: {made}")

    print("-- an upright picture, pulled wide without a word: told, and one setting puts black beside it instead")
    raw = os.path.join(TMP, "upright.raw")
    path = imported("upright", "videotestsrc num-buffers=3 pattern=white ! video/x-raw,format=I420,width=360,height=640 ! nvvideoconvert ! "
                    f"{MUX} batch-size=1 ! nvvideoconvert ! video/x-raw,format=I420 ! filesink location={raw}")

    def edges():
        """How bright the left edge and the middle of the first picture are."""
        played("upright", path)
        with open(raw, "rb") as f:
            row = f.read(640 * 241)[-640:]
        return row[4] > 200, row[320] > 200
    _, answer, said = tool("gps-check", path)
    told = [(d["element"], s["property"], s["value"]) for d in answer["diagnostics"] for s in d.get("settings", [])]
    check("360×640 pictures to 640×480" in said, f"not told: {answer['diagnostics']}")
    check_eq(edges(), (True, True), "nvstreammux fills its picture")
    code, answer, _ = tool("gps-edit", "edit", path, json.dumps(
        [{"op": "set_property", "element": element, "property": name, "value": value} for element, name, value in told]))
    check_eq((code, len(told)), (0, 1), f"what is said can be set: {answer}")
    check("pictures to 640×480" not in tool("gps-check", path)[2], "told once more")
    check_eq(edges(), (False, True), "enable-padding keeps the shape")

    print("-- a model whose file is not there: named, by a check and by a run, where DeepStream says NVDSINFER_CONFIG_FAILED")
    config = os.path.join(TMP, "detector.txt")
    with open(config, "w") as f:
        f.write("[property]\nonnx-file=not-there.onnx\n")
    path = imported("no file", f"{RAW} ! {MUX} batch-size=1 ! nvinfer config-file-path={config} ! fakesink")
    for name in "gps-check", "gps-run":
        code, answer, said = tool(name, path)
        check(answer["status"] == "error" and 'onnx-file "not-there.onnx" was not found.' in answer["message"], f"{name}: {said[-500:]}")

    print("-- parameters: from the command line, and as properties of an element")
    path = imported("sized", f"{RAW} ! {MUX} batch-size=1 ! nvvideoconvert ! {ENCODER} ! filesink location=none.h264")
    element = {called: name for name, called in factories(path).items()}
    mux, file = element["nvstreammux"], element["filesink"]
    exposed = [{"op": "expose_param", "name": n, "element": e, "property": p}
               for n, e, p in (("width", mux, "width"), ("height", mux, "height"), ("out", file, "location"))]
    code, answer, _ = tool("gps-edit", "edit", path, json.dumps(exposed))
    check_eq(code, 0, f"parameters: {answer}")

    def size_in(file):
        p = subprocess.run(["gst-launch-1.0", "-v", "filesrc", f"location={file}", "!", "h264parse", "!", "fakesink"],
                           capture_output=True, text=True, timeout=60)
        found = re.search(r"h264parse\d*\.GstPad:src: caps = .*?width=\(int\)(\d+), height=\(int\)(\d+)", p.stdout)
        return found and found.groups()

    small = ("width=320", "height=240")
    for params, size in (((), ("640", "480")), (small, ("320", "240"))):
        file = os.path.join(TMP, size[0] + ".h264")
        played("sized", path, f"out={file}", *params)
        check_eq(size_in(file), size, f"the video made with {params}")
    file = os.path.join(TMP, "element.h264")
    env = dict(with_plugin(PLUGIN, "registry.bin"), GPS_PIPELINE_PATH=TMP)
    p = subprocess.run(["gst-launch-1.0", "-q", "sized", f"out={file}", *small], capture_output=True, text=True, env=env, timeout=300)
    check_eq((p.returncode, size_in(file)), (0, ("320", "240")), f"the .conf as an element: {p.stderr[-500:]}")


def runtime_results(video, sound):
    """Read real detections at an open pad, without copying the video to Python."""
    path = imported("runtime", f"{video}identity ! fakesink sync=false{sound}", timeout_s=600)
    names = factories(path)
    sink = next(name for name, factory in names.items() if factory == "fakesink")
    output = next(name for name, factory in names.items() if factory == "identity")
    code, _, said = tool("gps-edit", "edit", path, json.dumps([{"op": "remove_element", "element": sink}]))
    check_eq(code, 0, f"open the video output: {said[-500:]}")
    folder = os.path.join(TMP, "export")
    code, _, said = tool("gps-ship", path, "traffic", folder, "--port", f"{output}.src=detections", timeout=300)
    check_eq(code, 0, f"export the detector: {said[-500:]}")
    if code:
        return
    run = subprocess.run([sys.executable, "-c", """
from gps_runtime import Pipeline
with Pipeline("./libtraffic.so", metadata_only=True) as pipe:
    pipe.start()
    cars = 0
    for frame in pipe.frames("detections", timeout_ms=60000):
        assert not frame.data
        for obj in frame.objects:
            if obj.label == "car" and obj.confidence > 0.5:
                assert obj.width > 0 and obj.height > 0 and obj.source_id == 0 and obj.class_id >= 0
                cars += 1
    print("Runtime detections:", cars)
    assert cars > 0
"""], cwd=folder, env=dict(ENV, PYTHONPATH="python"), capture_output=True, text=True, timeout=300)
    print(run.stdout[-300:])
    check_eq(run.returncode, 0, f"read detections with the runtime: {run.stderr[-1000:]}")


PYTHON_HEARS = """
import collections
from street import Street
street, heard = Street(), collections.Counter()
def look(picture):
    heard["pictures"] += 1
    for thing in picture.objects:
        assert 0 <= thing.left and thing.left + thing.width <= picture.width + 1, (thing, picture.width)
        heard[thing.label] += 1
street.on_objects(look)
street.start()
street.wait()
street.stop()
print(heard["pictures"], heard["car"])
"""
CPP_HEARS = """
#include <iostream>
#include "street.hpp"
int main() try {
  int pictures = 0, cars = 0;
  Street street;
  street.on_objects([&](const Street::FoundPicture& picture) {
    ++pictures;
    for (const auto& thing : picture.objects) cars += thing.label == "car" ? 1 : 0;
  });
  street.start();
  street.wait();
  street.stop();
  std::cout << pictures << " " << cars << std::endl;
} catch (const std::logic_error& e) {
  std::cout << "logic_error: " << e.what() << std::endl;
}
"""


def monitored(path):
    """[(factory, camera, label, count)]: what gps-monitor says was found, sample by sample."""
    code, _, said = tool("gps-monitor", path, "--json", timeout=300)
    check_eq(code, 0, f"gps-monitor: {said[-500:]}")
    called = factories(path)
    samples = [json.loads(line) for line in said.split("\n") if line.startswith('{"type":"sample"')]
    return [(called[e["element"]], *t.values()) for s in samples for e in s["elements"] for t in e.get("found", [])]


def looked_into(path):
    """The same frame before and behind a model and its boxes, of a film that would run through as fast as it can. The check
    before it counts for nothing in the time it may play; the model's start does."""
    print("-- one frame in three places", flush=True)
    names = {factory: element for element, factory in factories(path).items()}
    places = [o for f in ("nvinfer", "nvvideoconvert", "nvdsosd") for o in ("--inspect", f"{names[f]}.src")]
    code, answer, said = tool("gps-monitor", path, *places, "--matched", "--timeout-ms", "12000", "--json", timeout=300)
    check(code == 0 and answer["status"] in ("timeout", "eos"), f"gps-monitor --inspect: {code} {answer} {said[-300:]}")
    rows = [json.loads(line)["pictures"] for line in said.split("\n") if line.startswith("{") and '"pictures"' in line]
    check(len(rows) > 20, f"too few frames in all three places: {len(rows)}")
    check(all(len({p["marker"] for p in row}) == 1 and row[0]["marker"] for row in rows), "two frames in one row")
    # nvdsosd draws into the picture it is given: what stands before it is to be seen without.
    drawn = sum(row[1]["jpeg"] != row[2]["jpeg"] for row in rows)
    print(f"   {len(rows)} frames, {drawn} of them without boxes before nvdsosd and with them behind it")
    check(drawn > 0.9 * len(rows), "the boxes are seen before they are drawn")


def heard(path):
    """The written class tells a program what the model found, the same in both languages; gps-monitor says it for a person."""
    print("-- a program hears what the model finds")
    folder = os.path.join(TMP, "hears")
    for language in ("python", "cpp"):
        code, _, said = tool("gps-ship", path, "street", os.path.join(folder, language), "--code", language)
        check_eq(code, 0, f"the class in {language}: {said[-500:]}")

    in_python = says(sys.executable, "-c", PYTHON_HEARS, cwd=os.path.join(folder, "python"))
    pictures, cars = map(int, in_python.split())
    print(f"   {pictures} pictures, {cars} cars")
    check(pictures > 1000 and cars > 500, "few cars in a street full of them")
    with open(os.path.join(folder, "cpp", "main.cpp"), "w") as f:
        f.write(CPP_HEARS)
    says("cmake", "-S", "cpp", "-B", "build", "-DCMAKE_BUILD_TYPE=Release", cwd=folder)
    says("cmake", "--build", "build", cwd=folder)
    program = next(os.path.join("build", f) for f in os.listdir(os.path.join(folder, "build")) if f.startswith("street"))
    check_eq(says(program, cwd=folder), in_python, "C++ heard something else than Python")
    says("cmake", "-S", "cpp", "-B", "without", "-DDEEPSTREAM=/nowhere", cwd=folder)
    says("cmake", "--build", "without", cwd=folder)
    without = says(program.replace("build", "without", 1), cwd=folder)
    check("DeepStream" in without, f"built without DeepStream's headers: nothing says so: {without}")

    found = monitored(path)
    most = max((count for _, _, label, count in found if label == "car"), default=0)
    print(f"   gps-monitor: at most {most} cars at once")
    check_eq({factory for factory, *_ in found}, {"nvinfer"}, "who found it")
    check(0 < most < 100, "gps-monitor saw no car")


PYTHON_READS = """
from eye import Eye
eye = Eye()
eye.start()
pictures, things = 0, 0
while picture := eye.read_eye(seconds=20):
    assert picture.array().shape == (360, 640, 3), picture.array().shape
    assert all(0 <= t.left and t.left + t.width <= 641 and t.top + t.height <= 361 for t in picture.objects), picture.objects
    pictures, things, last = pictures + 1, things + len(picture.objects), picture
eye.stop()
print(pictures, things, last.array().any())
"""


def read_by_a_program(config):
    """The program gets the picture with what was found on it, and the pipeline ends although the program keeps the last one."""
    print("-- a program reads the pictures behind a tracker, and all of it comes to an end")
    path = imported("eye", f"nvurisrcbin uri=file://{SAMPLES}/streams/sample_720p.mp4 ! m.sink_0 nvstreammux name=m batch-size=1 width=1280 "
                    f"height=720 ! nvinfer config-file-path={config} ! {TRACKER} ! "
                    "nvvideoconvert ! video/x-raw,format=BGR,width=640,height=360 ! appsink name=eye sync=false")
    played("eye", path, timeout_s=300)
    folder = os.path.join(TMP, "reads")
    code, _, said = tool("gps-ship", path, "eye", folder, "--code", "python")
    check_eq(code, 0, f"the class: {said[-500:]}")
    pictures, things, seen = says(sys.executable, "-c", PYTHON_READS, cwd=folder).split()
    print(f"   {pictures} pictures, {things} things on them")
    check(int(pictures) > 1000 and int(things) > 1000 and seen == "True", "few pictures, or nothing on them")


def says(*command, cwd, begins=""):
    """The last line a program printed that begins so; it has to end well. (DeepStream prints lines of its own.)"""
    p = subprocess.run(command, cwd=cwd, env=ENV, capture_output=True, text=True, errors="replace", timeout=300)
    check_eq(p.returncode, 0, f"{command[0]}: {(p.stdout + p.stderr)[-1500:]}")
    return ([line for line in p.stdout.strip().split("\n") if line.startswith(begins)] or [""])[-1]


PYTHON_SHOWS = """
import sys, time
from shop import Shop
shop = Shop()
shop.start()
time.sleep(4)
shown = [shop.element(f"shown{i}").get_property("stats").get_value("rendered") for i in range(3)]
try:
    shop.add_camera("door", sys.argv[1])
    said = "joined"
except RuntimeError as refused:
    said = str(refused)
shop.stop()
print("shown:", sum(n > 9 for n in shown), said)
"""
CPP_SHOWS = """
#include <chrono>
#include <iostream>
#include <thread>
#include "shop.hpp"
int main() {
  Shop shop;
  shop.start();
  std::this_thread::sleep_for(std::chrono::seconds(4));
  int shown = 0;
  for (const char* name : {"shown0", "shown1", "shown2"}) {
    GstStructure* stats = nullptr;
    guint64 rendered = 0;
    g_object_get(shop.element(name), "stats", &stats, nullptr);
    gst_structure_get_uint64(stats, "rendered", &rendered);
    gst_structure_free(stats);
    shown += rendered > 9;
  }
  shop.stop();
  std::cout << "shown: " << shown << std::endl;
}
"""


def cameras():
    """More cameras than max-batch-size at the start are all shown, and another program that has the usual port is no harm."""
    print("-- three cameras with room for two, while another program has port 9000")
    film = f"file://{SAMPLES}/streams/sample_720p.mp4"
    line = (f"nvmultiurisrcbin name=cameras uri-list={film},{film},{film} max-batch-size=2 width=640 height=360 ! nvstreamdemux name=d "
            + " ".join(f"d.src_{i} ! queue ! fakesink name=shown{i} sync=true" for i in range(3)))
    with socket.create_server(("127.0.0.1", 9000)):
        path = imported("shop", line)
        checked("shop", path, {f"nvstreamdemux.src_{i}": [NVMM, "width=(int)640"] for i in range(3)})
        folder = os.path.join(TMP, "shop")
        for language in ("python", "cpp"):
            code, _, said = tool("gps-ship", path, "shop", os.path.join(folder, language), "--code", language)
            check_eq(code, 0, f"the class in {language}: {said[-500:]}")
        shown = says(sys.executable, "-c", PYTHON_SHOWS, film, cwd=os.path.join(folder, "python"), begins="shown: ")
        check(shown.startswith("shown: 3 camera door: ") and "max-batch-size" in shown, f"in Python: {shown!r}")
        with open(os.path.join(folder, "cpp", "main.cpp"), "w") as f:
            f.write(CPP_SHOWS)
        says("cmake", "-S", "cpp", "-B", "build", cwd=folder)
        says("cmake", "--build", "build", cwd=folder)
        check_eq(says("./build/shop", cwd=folder, begins="shown: "), "shown: 3", "cameras shown in C++")

    print("-- without its web server it mostly shows nothing: said, with the port that mends it")
    code, answer, said = tool("gps-check", imported("closed", line.replace("max-batch", "port=0 max-batch")))
    told = [(s["property"], s["value"]) for d in answer["diagnostics"] for s in d.get("settings", [])]
    check(answer["complete"] and told == [("port", "127.0.0.1:0")], f"port 0: {answer}")


def apart():
    """Two branches that take nothing in common. NVIDIA's elements say nothing of it, and the pipeline just ends."""
    print("-- two branches that share no format: named, and mended in one step")
    path = imported("apart", f"{RAW} ! {NVMM},format=NV12 ! nvvideoconvert name=lens ! tee name=t ! queue ! video/x-raw,format=BGRx ! "
                    "fakesink t. ! queue ! video/x-raw,format=I420 ! fakesink")
    code, answer, said = tool("gps-check", path)
    check("t gives the same to all its branches" in answer["message"], f"not named: {answer['message']!r}")
    code, answer, said = tool("gps-edit", "fix", path)
    check_eq(len(answer.get("made", [])), 1, f"mended: {said[-500:]}")
    checked("apart", path, {"nvvideoconvert2.src": ["BGRx", "!NVMM"], "videoconvert.src": ["I420"]})


# A network camera that plays a file: <port> <file>.
CAMERA = """
import sys
import gi
gi.require_version("Gst", "1.0")
gi.require_version("GstRtspServer", "1.0")
from gi.repository import GLib, Gst, GstRtspServer
Gst.init(None)
server, factory = GstRtspServer.RTSPServer(service=sys.argv[1]), GstRtspServer.RTSPMediaFactory()
factory.set_launch(f"( filesrc location={sys.argv[2]} ! qtdemux ! h264parse config-interval=1 ! rtph264pay name=pay0 pt=96 )")
server.get_mount_points().add_factory("/live", factory)
server.attach(None)
GLib.MainLoop().run()
"""
# Both say what they hear of a camera, how much of each was shown when they are asked, and how long the stop took.
PYTHON_YARD = """
import sys, time
from yard import Yard
yard = Yard()
yard.element("film").set_property("location", "film.mp4")
yard.on_camera(lambda number, plays: print("camera", number, "plays" if plays else "gone", flush=True))
yard.start()
print("started", flush=True)
for _ in sys.stdin:
    print("shown", *[yard.element(f"shown{i}").get_property("stats").get_value("rendered") for i in range(2)], flush=True)
before = time.monotonic()
yard.stop()
print("stopped", time.monotonic() - before, flush=True)
"""
CPP_YARD = """
#include <chrono>
#include <iostream>
#include <string>
#include "yard.hpp"
int main() {
  Yard yard;
  g_object_set(yard.element("film"), "location", "film.mp4", nullptr);
  yard.on_camera([](int number, bool plays) { std::cout << "camera " << number << (plays ? " plays" : " gone") << std::endl; });
  yard.start();
  std::cout << "started" << std::endl;
  for (std::string line; std::getline(std::cin, line);) {
    std::cout << "shown";
    for (const char* name : {"shown0", "shown1"}) {
      GstStructure* stats = nullptr;
      guint64 rendered = 0;
      g_object_get(yard.element(name), "stats", &stats, nullptr);
      gst_structure_get_uint64(stats, "rendered", &rendered);
      gst_structure_free(stats);
      std::cout << " " << rendered;
    }
    std::cout << std::endl;
  }
  const auto before = std::chrono::steady_clock::now();
  yard.stop();
  std::cout << "stopped " << std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count() << std::endl;
}
"""


class Heard:
    """A program whose lines are waited for, for a minute and a half at most."""

    def __init__(self, *command, cwd):
        self.said = []
        self.program = subprocess.Popen(command, cwd=cwd, env=ENV, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, text=True, errors="replace")
        self.limit = threading.Timer(90, self.program.kill)
        self.limit.daemon = True
        self.limit.start()

    def next(self, begins):
        """The words behind the next line's beginning; none when the program ended before it."""
        for line in self.program.stdout:
            self.said.append(line)
            if line.startswith(begins):
                return line[len(begins):].split()
        return []

    def shown(self):
        self.program.stdin.write("how many\n")
        self.program.stdin.flush()
        return [int(n) for n in self.next("shown")] or [0, 0]

    def stop(self):
        """The seconds its stop took."""
        self.program.stdin.close()
        took = float((self.next("stopped") or ["99"])[0])
        self.limit.cancel()
        check_eq(self.program.wait(), 0, "it ends well: " + "".join(self.said)[-1500:])
        return took


def opens(film):
    p = subprocess.run(["gst-launch-1.0", "-q", "filesrc", f"location={film}", "!", "qtdemux", "!", "fakesink"],
                       capture_output=True, text=True, timeout=60)
    check(p.returncode == 0 and "ERROR" not in p.stderr, f"{film} does not open: {p.stderr[-500:]}")


def comes_back():
    """A network camera goes: the program is told which, the other plays on, it is shown again in its place, and what was
    recorded of it all can be opened. (DeepStream asks it again only while somebody turns GLib's main loop.)"""
    print("-- one of two network cameras goes and comes back")
    if subprocess.run([sys.executable, "-c", CAMERA.split("from gi")[0]], capture_output=True).returncode != 0:
        return print("   skipped: no camera can be made here (gir1.2-gst-rtsp-server-1.0)")
    doors = [socket.create_server(("127.0.0.1", 0)) for _ in range(2)]
    ports = [str(door.getsockname()[1]) for door in doors]
    for door in doors:
        door.close()

    def camera(number):
        return subprocess.Popen([sys.executable, "-c", CAMERA, ports[number], f"{SAMPLES}/streams/sample_720p.mp4"])

    cameras, programs = [camera(0), camera(1)], {}
    folder, address = os.path.join(TMP, "yard"), ",".join(f"rtsp://127.0.0.1:{port}/live" for port in ports)
    line = (f"nvmultiurisrcbin name=cameras uri-list={address} max-batch-size=2 width=640 height=360 port=127.0.0.1:0 ! tee name=t "
            "t. ! queue ! nvstreamdemux name=d d.src_0 ! queue ! fakesink name=shown0 d.src_1 ! queue ! fakesink name=shown1 "
            "t. ! queue ! nvmultistreamtiler columns=2 rows=1 width=1280 height=360 ! videorate ! nvv4l2h264enc ! h264parse ! "
            f"mp4mux ! filesink name=film location={TMP}/engine.mp4")
    try:
        path = imported("yard", line)
        said_before = []  # one camera that goes ends all, and one that is off keeps all dark
        while len(said_before) < 9:
            code, answer, said = tool("gps-check", path)
            told = [(d["element"], s["property"], s["value"]) for d in answer["diagnostics"] for s in d.get("settings", [])]
            if not told:
                break
            said_before += told
            code, _, said = tool("gps-edit", "edit", path, json.dumps(
                [{"op": "set_property", "element": element, "property": name, "value": value} for element, name, value in told]))
            check_eq(code, 0, f"set: {said[-500:]}")
        check_eq(sorted(said_before), [("cameras", "rtsp-reconnect-interval", "5"), ("shown0", "async", "false"),
                                       ("shown1", "async", "false")], "said before it plays")
        for language in ("python", "cpp"):
            code, _, said = tool("gps-ship", path, "yard", os.path.join(folder, language), "--code", language)
            check_eq(code, 0, f"the class in {language}: {said[-500:]}")
        with open(os.path.join(folder, "cpp", "main.cpp"), "w") as f:
            f.write(CPP_YARD)
        says("cmake", "-S", "cpp", "-B", "build", cwd=folder)
        says("cmake", "--build", "build", cwd=folder)
        programs = {"python": Heard(sys.executable, "-c", PYTHON_YARD, cwd=os.path.join(folder, "python")),
                    "cpp": Heard("./yard", cwd=os.path.join(folder, "build"))}
        log = os.path.join(TMP, "engine.txt")
        with open(log, "w") as said:
            engine = subprocess.Popen([os.path.join(BIN, "gps-run"), path], env=ENV, stdout=subprocess.PIPE, stderr=said, text=True,
                                      errors="replace")
        for program in programs.values():
            program.next("started")
        time.sleep(7)  # a start is given 5 s
        cameras[1].kill()
        killed = time.monotonic()
        for name, program in programs.items():
            check_eq(program.next("camera"), ["1", "gone"], f"{name}: told of the camera")
        took = time.monotonic() - killed
        check(took < 2, f"it was told {took:.1f} s after the camera went")
        time.sleep(1)
        before = {name: program.shown() for name, program in programs.items()}
        time.sleep(2)  # back before DeepStream asks it the first time, 5 s after the last picture: it asks again much later
        for name, program in programs.items():
            other, lost = (now - then for now, then in zip(program.shown(), before[name]))
            check(other > 30 and lost < 5, f"{name}: while one is gone {other} pictures of the other, {lost} of its own")
        cameras[1] = camera(1)
        for name, program in programs.items():
            check_eq(program.next("camera"), ["1", "plays"], f"{name}: told that it is back")
        before = {name: program.shown() for name, program in programs.items()}
        time.sleep(1)
        for name, program in programs.items():
            other, back = (now - then for now, then in zip(program.shown(), before[name]))
            check(other > 10 and back > 10, f"{name}: once it is back {back} pictures of it, {other} of the other")
        engine.send_signal(signal.SIGINT)
        for name, program in programs.items():
            took = program.stop()
            print(f"   {name}: stopped in {took:.1f} s")
            check(took < 5, f"{name}: the stop took {took} s")
        check_eq(json.loads(engine.communicate(timeout=30)[0].strip().split("\n")[-1])["status"], "interrupted", "the engine's end")
        with open(log, errors="replace") as said:
            told = [line.strip() for line in said if "nothing" in line.lower()]
        gone = f"rtsp://127.0.0.1:{ports[1]}/live"
        check(len(told) == 2 and told[0] == f"Nothing has come from {gone} for 5 seconds." and
              re.fullmatch(f"{re.escape(gone)} gave nothing for \\d+ seconds and came back.", told[1]), f"gps-run named the camera: {told}")
        for film in (f"{folder}/python/film.mp4", f"{folder}/build/film.mp4", f"{TMP}/engine.mp4"):
            opens(film)
    finally:
        for one in [*cameras, *(program.program for program in programs.values())]:
            one.kill()


def recorded():
    """An mp4 behind the cameras: named when it is checked, and whole with what the button puts there."""
    print("-- an mp4 of the cameras can be opened")
    film = os.path.join(TMP, "film.mp4")
    line = (f"nvmultiurisrcbin name=cameras uri-list=file://{SAMPLES}/streams/sample_720p.mp4 max-batch-size=1 width=640 height=360 "
            "port=127.0.0.1:0 ! nvmultistreamtiler name=grid width=640 height=360 ! {}nvv4l2h264enc name=compress ! h264parse ! "
            f"mp4mux ! filesink location={film}")
    code, answer, said = tool("gps-check", imported("broken", line.format("")), "--timeout-ms", "30000")
    check("Put videorate before compress" in said, f"not named: {said[-800:]}")
    path = imported("whole", line.format("videorate ! "))
    code, answer, said = tool("gps-check", path, "--timeout-ms", "30000")
    check("The recording of" not in said, f"named although it is whole: {said[-800:]}")
    played("whole", path, timeout_s=300)
    opens(film)


def model():
    """DeepStream's own sample model, copied into the cache by gps-model: the engine is written beside it."""
    code, answer, said = tool("gps-model", "--sample", "--into", CACHE)
    check(code == 0 and answer["pipeline"].endswith("autovideosink"), f"gps-model --sample: {answer or said[-500:]}")
    config = answer["settings"]
    with open(config) as f:
        engine = os.path.join(os.path.dirname(config), re.search(r"^model-engine-file=(.*)$", f.read(), flags=re.M).group(1))
    first = "" if os.path.exists(engine) else " (the first time: a minute or more)"
    print(f"-- a model on the sample video, its boxes drawn{first}", flush=True)
    video = (f"filesrc location={SAMPLES}/streams/sample_720p.mp4 ! qtdemux name=file file.video_0 ! h264parse ! nvv4l2decoder ! "
             "mux.sink_0 nvstreammux name=mux batch-size=1 width=1280 height=720 batched-push-timeout=40000 ! "
             f"nvinfer config-file-path={config} ! nvvideoconvert ! ")
    sound = " file.audio_0 ! queue ! fakesink"
    path = imported("model", f"{video}{NVMM},format=RGBA ! nvdsosd ! fakesink sync=false{sound}", timeout_s=900)
    checked("model", path, {"qtdemux.video_0": ["video/x-h264"], "nvv4l2decoder.src": [NVMM, "NV12"],
                            "nvinfer.src": [NVMM, "width=(int)1280"]}, timeout_s=600)
    check(os.path.exists(engine), "the engine is kept, under the name in the settings")
    played("model", path, timeout_s=300)
    heard(path)
    empty = f"{RAW.replace('num-buffers=30', 'num-buffers=90 is-live=true')} ! {MUX} batch-size=1 ! nvinfer config-file-path={config} ! fakesink"
    check_eq(set(monitored(imported("empty", empty))), {("nvinfer", 0, "", 0)}, "a model that finds nothing says so")
    runtime_results(video, sound)
    looked_into(path)

    print("-- an element written as a script reads what the model found")
    ports = [{"name": n, "direction": d, "capsPreset": "VideoRaw", "capsDetail": "RGBA"} for n, d in (("sink", "Sink"), ("src", "Src"))]
    with open(os.path.join(TMP, "cars.json"), "w") as f:
        json.dump({"id": "gpscars", "longName": "Cars", "archetype": "VideoFilter", "ports": ports}, f)
    with open(os.path.join(TMP, "cars.gps"), "w") as f:
        f.write("on frame(f):\n    for o in f.objects():\n        if o.confidence > 0.5:\n"
                '            print("saw", o.label, o.confidence, o.left, o.top, o.width, o.height)\n')
    for args in (["new", f"{TMP}/cars.json"], ["set-script", "gpscars", f"{TMP}/cars.gps"], ["build", "gpscars"], ["install", "gpscars"]):
        code, answer, said = tool("gps-element", *args, timeout=300)
        check_eq(code, 0, f"{args[0]}: {answer.get('message', said[-800:])}")
    env = with_plugin(os.path.dirname(answer["module"]), "cars.bin")
    line = f"{video}video/x-raw,format=RGBA ! gpscars ! fakesink sync=false{sound}"
    p = subprocess.run(["gst-launch-1.0", *line.split()], capture_output=True, text=True, timeout=300, env=env)
    check_eq(p.returncode, 0, f"the element in gst-launch-1.0: {p.stderr[-500:]}")
    said = [line.split()[1:] for line in p.stdout.split("\n") if line.startswith("saw ")]
    cars = [[float(n) for n in numbers] for label, *numbers in said if label == "car"]
    print(f"   {len(said)} objects, {len(cars)} of them cars; the first: {said[:1]}")
    check(len(cars) > 500, f"few cars in a street full of them: {len(cars)}")
    check(all(0.5 < sure <= 1 and left >= 0 and top >= 0 and wide > 0 and high > 0 and left + wide <= 1281 and top + high <= 721
              for sure, left, top, wide, high in cars), "a car outside the picture, or no confidence")
    on_the_card(video, sound)
    over_a_line(config)
    read_by_a_program(config)
    in_a_window(config)
    of_ones_own()


def over_a_line(config):
    """DeepStream counts nothing without a tracker, and calls that a success: said, and mended in one step."""
    print("-- a line to cross, and nobody who follows them")
    lines = os.path.join(TMP, "lines.txt")
    with open(lines, "w") as f:
        f.write("[property]\nenable=1\nconfig-width=1280\nconfig-height=720\n\n"
                "[line-crossing-stream-0]\nenable=1\nline-crossing-cars=640;300;640;500;200;400;1100;400\nclass-id=-1\nmode=loose\n")
    path = imported("line", f"nvurisrcbin uri=file://{SAMPLES}/streams/sample_720p.mp4 ! m.sink_0 nvstreammux name=m batch-size=1 width=1280 "
                    f"height=720 ! nvinfer config-file-path={config} ! nvdsanalytics config-file={lines} ! fakesink sync=false")
    code, answer, _ = tool("gps-check", path)
    told = [d for d in answer["diagnostics"] if "counts nothing" in d["message"]]
    check(answer["status"] == "ok" and [(d["between"], [s["property"] for s in d["settings"]]) for d in told]
          == [(["nvtracker"], ["ll-lib-file"])], f"not said: {answer}")
    code, answer, said = tool("gps-edit", "fix", path)
    check(code == 0 and answer["made"] == ["Put nvtracker behind nvinfer_2"], f"mended: {answer or said[-500:]}")
    check(not answer.get("left"), f"left: {answer.get('left')}")


def onnx(path, names, from_spots=False):
    """A model of 64 x 64 pictures that sees the same two things in each: written byte by byte, for nothing here makes one. It tells of
    every spot of the picture what is near it: in pixels, or as YOLOX does, counted from the spot."""
    def number(n):
        out = b""
        while n > 0x7F:
            out, n = out + bytes([n & 0x7F | 0x80]), n >> 7
        return out + bytes([n])

    def field(at, value):
        if isinstance(value, int):
            return number(at << 3) + number(value)
        value = value.encode() if isinstance(value, str) else value
        return number(at << 3 | 2) + number(len(value)) + value

    def slot(name, *dims):
        shape = b"".join(field(1, field(1, d)) for d in dims)
        return field(1, name) + field(2, field(1, field(1, 1) + field(2, shape)))

    def table(name, kind, letter, values, *dims):
        return b"".join(field(1, d) for d in dims) + field(2, kind) + field(8, name) + field(9, struct.pack(f"<{len(values)}{letter}", *values))

    def node(kind, inputs, output, *more):
        return b"".join(field(1, i) for i in inputs) + field(2, output) + field(4, kind) + b"".join(field(5, m) for m in more)

    things = {(8, 2, 3): (16, 30, 16, 20, 0.9, 0), (8, 6, 5): (48, 44, 12, 8, 0, 0.8)}  # middle, width and height, a number a class
    told = []
    for size in (8, 16, 32):
        for row, column in itertools.product(range(64 // size), repeat=2):
            x, y, wide, high, *sure = things.get((size, column, row), ((column + 0.5) * size, (row + 0.5) * size, size, size, 0, 0))
            told.append([x / size - column, y / size - row, math.log(wide / size), math.log(high / size), 1, *sure] if from_spots
                        else [x, y, wide, high, *sure])
    shape = [1, len(told), len(told[0])] if from_spots else [1, len(told[0]), len(told)]
    numbers = [n for thing in (told if from_spots else zip(*told)) for n in thing]
    graph = (field(1, node("ReduceMean", ["images"], "mean",
                           field(1, "axes") + field(8, 1) + field(8, 2) + field(8, 3) + field(20, 7)))
             + field(1, node("Mul", ["mean", "none"], "zero")) + field(1, node("Reshape", ["zero", "shape"], "flat"))
             + field(1, node("Add", ["flat", "numbers"], "out")) + field(2, "two_things")
             + field(5, table("none", 1, "f", [0.0], 1)) + field(5, table("shape", 7, "q", [1, 1, 1], 3))
             + field(5, table("numbers", 1, "f", numbers, *shape))
             + field(11, slot("images", 1, 3, 64, 64)) + field(12, slot("out", *shape)))
    with open(path, "wb") as f:
        f.write(field(1, 7) + field(8, field(1, "") + field(2, 11)) + field(7, graph)
                + field(14, field(1, "names") + field(2, str(dict(enumerate(names))))))


def of_ones_own():
    """From an .onnx to its boxes: gps-model reads its numbers, writes and builds what nvinfer needs, and it works in a pipeline."""
    print("-- a model of one's own")
    model = os.path.join(TMP, "site", "helmet v2.onnx")
    os.makedirs(os.path.dirname(model))
    onnx(model, ["helmet", "vest"])
    code, answer, said = tool("gps-model", model, timeout=600)
    check(code == 0 and answer["prepare"] == 1 and not answer["sure"] and len(answer["ways"]) == 3, f"gps-model: {answer or said[-900:]}")
    print("   it reads", answer["reads"])
    seen = answer["picturesSeen"]
    check(seen > 10, f"{seen} pictures seen")
    for way in answer["ways"]:
        check_eq([(f["name"], f["times"]) for f in way["found"]], [("helmet", seen), ("vest", seen)], way["words"])
        check(way["pictures"] and all(open(p, "rb").read(4) == b"\x89PNG" for p in way["pictures"]), f"its pictures: {way}")

    engine = model + "_b1_gpu0_fp16.engine"
    made = os.path.getmtime(engine)
    street = f"nvurisrcbin uri=file://{SAMPLES}/streams/sample_720p.mp4 ! m.sink_0 nvstreammux name=m batch-size=1 width=1280 height=720"
    path = imported("own", f'{street} ! nvinfer config-file-path="{answer["settings"]}" ! fakesink sync=false', timeout_s=300)

    def noted():
        code, reply, said = tool("gps-check", path)
        check(code == 0 and reply["status"] == "ok", f"its pipeline: {reply or said[-500:]}")
        return [d["message"] for d in reply["diagnostics"] if d["element"].startswith("nvinfer")]

    check_eq(noted(), [], "nothing to say of what gps-model wrote")
    check_eq({(label, count) for _, _, label, count in monitored(path)}, {("helmet", 1), ("vest", 1)}, "in each picture")
    check_eq(os.path.getmtime(engine), made, "the prepared model is used, not made again")
    os.utime(model, (made + 60, made + 60))  # trained again
    check(any("is newer than" in m for m in noted()), f"a model that changed: {noted()}")
    code, answer, said = tool("gps-model", model, "--prepare", "1", timeout=600)
    check(code == 0 and answer["sure"] and os.path.getmtime(engine) > made, f"made again: {answer or said[-900:]}")

    model = os.path.join(TMP, "site", "spots.onnx")
    onnx(model, ["helmet", "vest"], from_spots=True)
    code, answer, said = tool("gps-model", model, "--prepare", "1", timeout=600)
    check(code == 0 and "squares" in answer["reads"], f"told from its spot: {answer or said[-900:]}")
    path = imported("spots", f'{street} ! nvinfer config-file-path="{answer["settings"]}" ! fakesink sync=false', timeout_s=300)
    check_eq({(label, count) for _, _, label, count in monitored(path)}, {("helmet", 1), ("vest", 1)}, "in each picture, from its spot")


def in_a_window(config):
    """A tracker waits, as it stops, for the pictures a window still holds: the program and the classes close the window first."""
    print("-- followed, shown in a window, and stopped")
    if not shutil.which("Xvfb"):
        print("   skipped: no Xvfb here")
        return
    screen = subprocess.Popen(["Xvfb", ":77", "-screen", "0", "800x600x24"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        ENV["DISPLAY"] = ":77"
        path = imported("window", f"nvurisrcbin uri=file://{SAMPLES}/streams/sample_720p.mp4 ! m.sink_0 nvstreammux name=m batch-size=1 "
                        f"width=640 height=360 ! nvinfer config-file-path={config} ! nvtracker ll-lib-file={SAMPLES}/../lib/libnvds_nvmultiobjecttracker.so "
                        f"ll-config-file={SAMPLES}/configs/deepstream-app/config_tracker_NvSORT.yml ! nvvideoconvert ! video/x-raw,format=BGRx ! ximagesink")
        code, answer, said = tool("gps-run", path, "--timeout-ms", "12000", timeout=60)
        check(answer.get("status") == "timeout" and "by force" not in said, f"the program does not let go: {said[-500:]}")
        folder = os.path.join(TMP, "window")
        code, _, said = tool("gps-ship", path, "window", folder, "--code", "python")
        check_eq(code, 0, f"the class: {said[-500:]}")
        run = subprocess.run([sys.executable, "-c", "from window import Window\nw = Window()\nw.start()\nw.wait(3)\nw.stop()\nprint('stopped')"],
                             cwd=folder, env=ENV, capture_output=True, text=True, timeout=60)
        check("stopped" in run.stdout, f"the class does not let go: {run.stderr[-500:]}")
    except subprocess.TimeoutExpired as e:
        check(False, f"it never stops: {e.cmd}")
    finally:
        screen.kill()
        screen.wait()


def on_the_card(video, sound):
    """examples/mosaic draws with a CUDA function of its own: the picture changes where something was found, and nowhere else."""
    print("-- an element with a CUDA function of its own")
    if not (shutil.which("nvcc") or os.path.exists("/usr/local/cuda/bin/nvcc")):
        print("   skipped: no CUDA compiler here")
        return
    for args in (["import", MOSAIC], ["build", "mosaic"], ["install", "mosaic"]):
        code, answer, said = tool("gps-element", *args, timeout=300)
        check_eq(code, 0, f"{args[0]}: {answer.get('message', said[-800:])}")
    env = with_plugin(os.path.dirname(answer["module"]), "mosaic.bin")
    pictures = []
    for element in ("identity", "mosaic cells=1"):
        file = os.path.join(TMP, element.split()[0] + ".nv12")
        line = f"{video}{NVMM},format=NV12 ! {element} ! nvvideoconvert ! video/x-raw,format=NV12 ! identity eos-after=30 ! filesink location={file}{sound}"
        p = subprocess.run(["gst-launch-1.0", *line.split()], capture_output=True, text=True, timeout=300, env=env)
        check_eq(p.returncode, 0, f"{element} in gst-launch-1.0: {p.stderr[-500:]}")
        with open(file, "rb") as f:
            pictures.append(f.read()[-(1280 * 720 * 3 // 2):][::97])  # some of the last picture's bytes
    before, after = pictures
    changed = sum(b != a for b, a in zip(before, after)) / len(before)
    print(f"   {changed:.0%} of the picture changed")
    check(len(before) == len(after) and 0.01 < changed < 0.6, f"changed: {changed}")


# Four black pictures as x264enc makes them of a webcam's 4:2:2 when nobody asks for a profile.
FINER = """
AAAAAQkQAAAAAWd6AAq82UQmwFqDAwMgAAADACAAAAeR4kSywAAAAAFo6+yyLAAAAAEGBf//7NxF6b3m2Ui3lizYINkj7u94MjY0IC0gY29yZSAxNjMgcjMwNjAg
NWRiNmFhNiAtIEguMjY0L01QRUctNCBBVkMgY29kZWMgLSBDb3B5bGVmdCAyMDAzLTIwMjEgLSBodHRwOi8vd3d3LnZpZGVvbGFuLm9yZy94MjY0Lmh0bWwgLSBv
cHRpb25zOiBjYWJhYz0xIHJlZj0zIGRlYmxvY2s9MTowOjAgYW5hbHlzZT0weDM6MHgxMTMgbWU9aGV4IHN1Ym1lPTcgcHN5PTEgcHN5X3JkPTEsMDA6MCwwMCBt
aXhlZF9yZWY9MSBtZV9yYW5nZT0xNiBjaHJvbWFfbWU9MSB0cmVsbGlzPTEgOHg4ZGN0PTEgY3FtPTAgZGVhZHpvbmU9MjEsMTEgZmFzdF9wc2tpcD0xIGNocm9t
YV9xcF9vZmZzZXQ9LTIgdGhyZWFkcz0yIGxvb2thaGVhZF90aHJlYWRzPTEgc2xpY2VkX3RocmVhZHM9MCBucj0wIGRlY2ltYXRlPTEgaW50ZXJsYWNlZD0wIGJs
dXJheV9jb21wYXQ9MCBjb25zdHJhaW5lZF9pbnRyYT0wIGJmcmFtZXM9MyBiX3B5cmFtaWQ9MiBiX2FkYXB0PTEgYl9iaWFzPTAgZGlyZWN0PTEgd2VpZ2h0Yj0x
IG9wZW5fZ29wPTAgd2VpZ2h0cD0yIGtleWludD0zMDAga2V5aW50X21pbj0zMCBzY2VuZWN1dD00MCBpbnRyYV9yZWZyZXNoPTAgcmNfbG9va2FoZWFkPTQwIHJj
PWNiciBtYnRyZWU9MSBiaXRyYXRlPTUwIHJhdGV0b2w9MSwwIHFjb21wPTAsNjAgcXBtaW49MCBxcG1heD02OSBxcHN0ZXA9NCB2YnZfbWF4cmF0ZT01MCB2YnZf
YnVmc2l6ZT0zMCBuYWxfaHJkPW5vbmUgZmlsbGVyPTAgaXBfcmF0aW89MSw0MCBhcT0xOjEsMDAAgAAAAAFliIQAX/7lReZZHWggmESk/HQmJ2lwqNxVeffhAAAA
AQkwAAAAAUGaI2xCf/pbtgAAAAEJUAAAAAFBnkF4hP8ZEQAAAAEJUAAAAAEBnmJqR/8fUA==
"""


def off_the_card():
    """On the way to a program: what fails or crashes there says nothing by itself, so who it was is told, with what mends it."""
    mux = f"nvstreammux name=m width=640 height=360 batch-size={{}} ! nvvideoconvert name=out ! video/x-raw,format=RGBA"
    film = f"nvurisrcbin uri=file://{SAMPLES}/streams/sample_720p.mp4 ! m.sink_"
    for name, line, who, words, put in (
            ("a batch of two cameras", f"{film}0 {film}1 {mux.format(2)} ! fakesink", "out", "batches of 2", "nvmultistreamtiler"),
            ("another size in GStreamer 1.20", f"{film}0 {mux.format(1)} ! videoscale name=half ! video/x-raw,width=320,height=180 ! fakesink",
             "half", "It crashed", "nvvideoconvert")):
        print(f"-- {name}: the element is named, not the camera")
        path = imported(name, line)
        code, answer, said = tool("gps-check", path)
        if put == "nvvideoconvert" and answer.get("status") == "ok":
            print("   this GStreamer does not crash there")
            continue
        check_eq((answer.get("status"), answer.get("errorElement")), ("error", who), f"check: {said[-500:]}")
        check(words in answer["message"], answer["message"])
        code, answer, said = tool("gps-run", path)
        check(answer.get("status") == "error" and answer["message"].startswith(who + ": ") and words in answer["message"], f"run: {said[-500:]}")
        code, answer, said = tool("gps-edit", "fix", path)
        check(code == 0 and any(put in made for made in answer["made"]), f"mended: {said[-500:]}")
        checked(name, path, {})


def finer():
    print("-- a recording with finer colours than the card's decoder takes: DeepStream says it lacks memory, we say what it is")
    file = os.path.join(TMP, "webcam.h264")
    with open(file, "wb") as f:
        f.write(base64.b64decode(FINER))
    for name, line in (("alone", f"filesrc location={file} ! h264parse ! nvv4l2decoder ! fakesink"),
                       ("inside", f"nvurisrcbin uri=file://{file} ! fakesink")):
        path = imported(name, line)
        for program in ("gps-check", "gps-run"):
            _, reply, said = tool(program, path)
            check(reply.get("status") == "error" and "H.264 with 4:2:2 colours" in reply["message"], f"{program} {name}: {reply or said[-500:]}")


def main():
    code, answer, _ = tool("gps-inspect", "element", "nvstreammux")
    if code != 0 or "padTemplates" not in answer:
        print("skipped: there is no nvstreammux here")
        return SKIPPED
    for part in {"elements": (elements, finer), "cameras": (cameras, comes_back, recorded, apart, off_the_card), "model": (model,)}[GROUP]:
        part()
    return finish("deepstream_test " + GROUP)


try:
    sys.exit(main())
finally:
    shutil.rmtree(TMP, ignore_errors=True)
