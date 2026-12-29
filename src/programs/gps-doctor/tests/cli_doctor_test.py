#!/usr/bin/env python3
# cli_doctor_test.py – gps-doctor: the check, a report with nothing private in
# it, and the usage.
# SPDX-License-Identifier: MIT
import json
import os
import shutil
import subprocess
import sys
import tempfile

from clitest import at_terminal

PROGRAM, LIBRARY = sys.argv[1:3]  # the library: a plugin that holds the element gpstestsound
failed = False


def check(cond, text):
    global failed
    if not cond:
        failed = True
        print("FAIL", text)


def run(*args, env=None):
    p = subprocess.run([PROGRAM, *args], capture_output=True, text=True, timeout=60, env=env)
    lines = p.stdout.splitlines()
    check(len(lines) == 1, f"{args}: one line, got {lines}")
    return p.returncode, json.loads(lines[-1]) if lines else {}


def main():
    with tempfile.TemporaryDirectory(prefix="gps-doctor-") as tmp:
        env = {**os.environ, "GPS_USER_DIR": os.path.join(tmp, "user")}

        print("-- check")
        code, d = run("check", env=env)
        check(code == (0 if d.get("ready") else 1) and d["ok"] and d["minimum"] == "1.20" and d["app"] and
              d["system"] and d["arch"], f"check: {code} {d}")
        check(not d["ready"] or (d["gstreamer"].startswith("1.") and "GStreamer" in d["text"]), f"ready: {d}")

        for part in d["missing"]:
            check(part["purpose"] and part["text"], f"what is missing says what it is for: {part}")
        check(bool(d["install"]) == any(p["command"] for p in d["missing"]), f"one command for all: {d}")
        # An empty registry: everything usual is missing, and named in one line.
        bare = {**env, "GST_PLUGIN_SYSTEM_PATH_1_0": "", "GST_PLUGIN_PATH_1_0": "", "GST_PLUGIN_PATH": "",
                "GST_REGISTRY_1_0": os.path.join(tmp, "none.reg"), "PATH": tmp}
        _, d = run("check", env=bare)
        check(d["ready"] and "sudo apt install gstreamer1.0-plugins-base gstreamer1.0-plugins-good" in d["install"] and
              d["install"].count("sudo") == 1 and "build-essential" in d["install"], f"nothing installed: {d}")

        print("-- check, for a person: words, and the command alone in its line")
        code, seen = at_terminal(PROGRAM, "check", env=bare)
        lines = seen.splitlines()
        check(code == 0 and lines[0] == f"✓ Pipelines can play here: {d['text']}." and lines[-1] == d["install"] and
              all(any(p["purpose"] in line for line in lines) for p in d["missing"]), f"in words: {code} {seen}")
        code, seen = at_terminal(PROGRAM, "check", "--json", env=bare)
        check(json.loads(seen) == d, f"--json in a terminal: {seen}")
        code, seen = at_terminal(PROGRAM, "chek", env=env)
        check(code == 2 and seen.startswith("gps-doctor check ") and seen.count("\n") == 1, f"a slip: {code} {seen}")

        print("-- report: nothing private")
        home = os.path.expanduser("~")
        log = os.path.join(tmp, "log.txt")
        with open(log, "w") as f:
            f.write(f"opened {home}/cams/a.conf\nsecond line\n")
        code, r = run("report", "--title", "Run fails", "--action", f"pressed Run in {home}/x", "--log", log, env=env)
        check(code == 0 and r["title"] == "Run fails" and r["url"].startswith("https://github.com/"), f"report: {r}")
        check(home not in r["body"] and "~/cams/a.conf" in r["body"] and "second line" in r["body"] and
              "pressed Run in ~/x" in r["body"], f"private: {r['body']}")
        code, r = run("report", "--log", os.path.join(tmp, "none"), env=env)
        check(code == 1 and "cannot read" in r["error"], f"no log: {r}")

        print("-- check-package")
        pkg = os.path.join(tmp, "pkg")
        os.makedirs(os.path.join(pkg, "gps"), exist_ok=True)
        with open(os.path.join(pkg, "gps", "manifest.json"), "w") as f:
            json.dump({"name": "gpstestsound", "version": "1.0", "description": "", "params": [], "ports": []}, f)
        with open(os.path.join(pkg, "gps", "dependencies.json"), "w") as f:
            json.dump({"gstreamerElements": ["identity", "fakesink"], "nvidia": False, "bundledPlugins": [], "files": []}, f)
        library = os.path.join(pkg, "libgpstestsound.so")
        shutil.copy(LIBRARY, library)
        code, p = run("check-package", pkg, env=env)
        check(code == 0 and p["ok"] and p["ready"] and p["name"] == "gpstestsound" and not p["missingArtifacts"] and
              p["libraryProblem"] == "" and
              not p["missingElements"] and not p["missingFiles"], f"ready package: {code} {p}")
        code, seen = at_terminal(PROGRAM, "check-package", pkg, env=env)
        check(code == 0 and seen.strip() == "✓ Package gpstestsound can run here.", f"ready package words: {code} {seen}")

        with open(library, "w") as f:
            f.write("no library")
        code, p = run("check-package", pkg, env=env)
        check(code == 1 and p["ok"] and not p["ready"] and not p["missingArtifacts"] and p["libraryProblem"],
              f"a file that is no library: {code} {p}")
        code, seen = at_terminal(PROGRAM, "check-package", pkg, env=env)
        check(code == 1 and "libgpstestsound.so cannot be used:\n  " + p["libraryProblem"] in seen,
              f"no library, in words: {code} {seen}")
        shutil.copy(LIBRARY, library)

        with open(os.path.join(pkg, "gps", "dependencies.json"), "w") as f:
            json.dump({"gstreamerElements": ["definitely_not_a_real_gst_element"], "nvidia": True,
                       "bundledPlugins": ["plugins/libgstmissing.so"],
                       "files": [os.path.join(tmp, "missing_model.engine")]}, f)
        code, p = run("check-package", pkg, env=bare)
        check(code == 1 and p["ok"] and not p["ready"] and p["nvidiaRequired"] and not p["nvidiaPresent"] and
              "plugins/libgstmissing.so" in p["missingArtifacts"] and
              len(p["missingElements"]) == 1 and len(p["missingFiles"]) == 1, f"broken package: {code} {p}")
        code, seen = at_terminal(PROGRAM, "check-package", pkg, env=bare)
        check(code == 1 and "✗ Package gpstestsound cannot run here." in seen and "missing_model.engine" in seen,
              f"broken package words: {code} {seen}")

        code, p = run("check-package", os.path.join(tmp, "nope"), env=env)
        check(code == 1 and not p["ok"] and "cannot read" in p.get("error", ""), f"missing package: {code} {p}")

        print("-- usage")
        for args in ([], ["what"], ["check", "x"], ["check-package"], ["check-package", "a", "b"],
                     ["report", "--title"], ["report", "--what", "x"]):
            code, d = run(*args, env=env)
            check(code == 2 and "gps-doctor check" in d.get("error", ""), f"usage {args}: {d}")
    print("cli_doctor_test:", "FAILED" if failed else "passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
