"""gps-monitor: what the window and the MCP tool rely on: the sample's keys, SIGTERM, the exit codes, a bad file, a template, a plugin printing to stdout."""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile

KEYS = ["element", "ageMs", "queueMs", "queueFull", "processingMs", "pendingMs", "waitingMs", "processingCycles", "dropRatePercent",
        "qosProcessed", "qosDropped", "lostBuffers", "inputBuffers", "outputBuffers", "inThread", "outThread", "pads"]
failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def main():
    exe = sys.argv[1]
    tmp = tempfile.mkdtemp(prefix="gps-monitor-")

    def conf(name, text, header="[gstpipestudio]\nversion=1\n\n"):
        path = os.path.join(tmp, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(header + text)
        return path

    def run(*args):
        p = subprocess.run([exe, *args], capture_output=True, text=True, errors="replace", timeout=60)
        return p.returncode, [json.loads(l) for l in p.stdout.split("\n") if l]

    src = "[element:v]\nfactory=videotestsrc\n{}\n"
    sink = "[element:k]\nfactory=fakesink\n{}\n"
    link = "[link:0]\nsrc=v\nsrcpad=src\nsink=k\nsinkpad=sink\n"
    try:
        # a live run ended by SIGTERM, as the GUI and the MCP tool end it: samples as they come, then "interrupted"
        live = conf("live.conf", src.format("prop.is-live=true\n") + sink.format("") + link)
        p = subprocess.Popen([exe, live], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        first = json.loads(p.stdout.readline())  # it comes while the run goes on
        check(p.poll() is None, "a sample comes before the run ends")
        p.send_signal(signal.SIGTERM)
        rest = [json.loads(l) for l in p.stdout.read().split("\n") if l]
        code = p.wait(timeout=10)
        check(code == 0 and rest and rest[-1].get("status") == "interrupted", f"SIGTERM: {code} {rest[-1:]}")
        samples = [first] + rest[:-1]
        check(all(s.get("type") == "sample" and s["elapsedMs"] > 0 for s in samples), "every line but the last is a sample")
        check([e["element"] for e in first["elements"]] == ["v", "k"], f"elements in plan order: {first['elements']}")
        check(all(list(e) == KEYS for s in samples for e in s["elements"]), f"keys: {list(first['elements'][0])}")
        check(first["elements"][0]["queueMs"] is None and first["elements"][1]["pendingMs"] is None, "unknown numbers are null")
        check(sum(s["elements"][0]["outputBuffers"] for s in samples) > 0, "buffers are counted")

        code, lines = run(live, "--timeout-ms", "400")
        check(code == 0 and lines[-1].get("status") == "timeout", f"timeout: {code} {lines[-1:]}")
        check(lines[-1]["explanation"] is None, "too short to say what sets the pace")
        # one element: only its numbers, with what goes through its pads
        code, lines = run(live, "--timeout-ms", "900", "--element", "k", "--json")
        alone = [l for l in lines if l.get("type") == "sample"]
        check(code == 0 and alone and all([e["element"] for e in s["elements"]] == ["k"] for s in alone), f"--element: {code} {lines[:1]}")
        pads = alone[-1]["elements"][0]["pads"]
        check([(p["pad"], p["out"], p["other"]) for p in pads] == [("sink", False, "v")], f"its pads: {pads}")
        check(pads[0]["caps"].startswith("video/x-raw") and pads[0]["buffers"] > 0, f"what flows: {pads}")
        code, lines = run(live, "--timeout-ms", "400", "--element", "nobody", "--json")
        check(code != 0 and not any(l.get("type") == "sample" for l in lines), f"--element of whom: {code} {lines}")
        code, lines = run(live, "--timeout-ms", "2600")
        why = lines[-1]["explanation"]
        check(code == 0 and why["kind"] == "fine" and why["what"].startswith("It keeps up."), f"what sets the pace: {why}")

        # refused and error are 1 (gps-run says 3 for refused); refused before it played: no sample
        code, lines = run(conf("free.conf", src.format("")))
        check(code == 1 and [l.get("status") for l in lines] == ["refused"], f"refused: {code} {lines}")
        code, lines = run(conf("none.conf", "[element:x]\nfactory=no_such_element_xyz\n"))
        check(code == 1 and [l.get("status") for l in lines] == ["error"], f"error: {code} {lines}")

        # one picture, and the file the pipeline would write is not touched
        kept, picture = os.path.join(tmp, "kept.raw"), os.path.join(tmp, "now.jpg")
        writes = conf("writes.conf", src.format("") + sink.replace("fakesink", "filesink").format(f"prop.location={kept}\n") + link)
        code, lines = run(writes, "--picture", picture, "--after-ms", "50")
        check(code == 0 and lines == [{"status": "ok", "message": "", "file": picture, "element": "v", "width": 320, "height": 240,
                                       "cameras": 1}], f"picture: {code} {lines}")
        with open(picture, "rb") as f:
            check(f.read(2) == b"\xff\xd8", "a JPEG")
        check(not os.path.exists(kept), "nothing is written meanwhile")
        code, lines = run(writes, "--inspect", "v.src", "--timeout-ms", "800", "--json")
        pictures = [p for line in lines for p in line.get("pictures", [])]
        check(code == 0 and pictures and all(p["view"] == 0 and p["jpeg"].startswith("_9j") for p in pictures),
              "inspection streams JPEG samples")
        check(not os.path.exists(kept), "inspection leaves the output file alone")
        code, lines = run(writes, "--inspect", "v.src", "--inspect", "v.src", "--timeout-ms", "300")
        check(code == 2 and lines[-1]["error"] == "Choose v.src only once.", f"twice the same: {code} {lines}")
        code, lines = run(writes, "--inspect", "v.scr", "--timeout-ms", "300")
        check(code == 2 and lines[-1]["error"] == "v.scr gives no unpacked video. These do: v.src", f"a wrong name: {code} {lines}")
        grey = conf("grey.conf", "[element:v]\nfactory=videotestsrc\nprop.is-live=true\n[element:g]\nfactory=videobalance\nprop.saturation=0\n"
                                 "[element:e]\nfactory=fakesink\n[link:0]\nsrc=v\nsrcpad=src\nsink=g\nsinkpad=sink\n[link:1]\nsrc=g\nsrcpad=src\nsink=e\nsinkpad=sink\n")
        code, lines = run(grey, "--inspect", "v.src", "--inspect", "g.src", "--matched", "--timeout-ms", "1500", "--json")
        groups = [l["pictures"] for l in lines if l.get("pictures")]
        check(code == 0 and len(groups) > 5 and all(len(g) == 2 and g[0]["marker"] == g[1]["marker"] > 0 and g[0]["jpeg"] != g[1]["jpeg"] for g in groups),
              f"an ordinary pipeline: each frame before and after the filter: {code} {len(groups)}")
        code, lines = run(writes, "--picture", picture, "--at", "nobody")
        check(code == 1 and lines == [{"status": "error", "message": "there is no element nobody"}], f"of whom: {code} {lines}")
        code, lines = run(writes, "--picture")
        check(code == 2 and "error" in lines[0], f"which file: {code} {lines}")

        # a bad file and bad usage are 2 with one {"error"} line; the message has no path in front
        missing = os.path.join(tmp, "missing.conf")
        code, lines = run(missing)
        check(code == 2 and lines == [{"error": "cannot read " + missing}], f"missing file: {code} {lines}")
        code, lines = run(conf("bad.conf", "[gstpipestudio]\nversion=1\nnonsense\n", header=""))
        check(code == 2 and len(lines) == 1 and lines[0].get("error", "").startswith("line 3: "), f"bad file: {code} {lines}")
        for args in ([], [live, "n=3"], [live, "--timeout-ms"], [live, "--timeout-ms", "x"]):
            code, lines = run(*args)
            check(code == 2 and len(lines) == 1 and "error" in lines[0], f"usage {args[1:]}: {code} {lines}")

        # a template reference; a plugin that prints to stdout cannot break the lines (json.loads above reads each)
        conf("templates/cam.conf", src.format("prop.num-buffers=3\n"))
        plan = conf("tmpl.conf", "[template:c#1]\ntemplate=cam\n\n" + sink.format("prop.dump=true\n")
                    + "[link:0]\nsrc=c#1\nsrcpad=v.src\nsink=k\nsinkpad=sink\n")
        code, lines = run(plan)
        check(code == 0 and lines[-1].get("status") == "eos" and lines[0].get("type") == "sample", f"template: {code} {lines[-1:]}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("cli_monitor_extra_test:", "FAILED" if failures else "ok")
    return 1 if failures else 0


sys.exit(main())
