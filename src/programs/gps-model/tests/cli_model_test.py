#!/usr/bin/env python3
# cli_model_test.py – gps-model: its help, what it refuses, and what it asks
# for. Whole models are fitted in tests/deepstream.
# SPDX-License-Identifier: MIT
import json
import os
import subprocess
import sys
import tempfile

from clitest import check, check_eq, finish

PROGRAM = sys.argv[1]


def run(*args):
    p = subprocess.run([PROGRAM, *args], capture_output=True, text=True, timeout=60)
    lines = p.stdout.splitlines()
    check(len(lines) == 1, f"{args}: one line, got {lines}")
    return p.returncode, json.loads(lines[-1]) if lines else {}


def main():
    said = subprocess.run([PROGRAM, "--help"], capture_output=True, text=True, timeout=60).stdout
    check(said.startswith("Usage: gps-model ") and "1  0 to 1, red first" in said, f"the help: {said}")

    with tempfile.TemporaryDirectory(prefix="gps-model-") as tmp:
        model = os.path.join(tmp, "helmet.onnx")
        for slip in ([], ["--video"], [model, "--size", "wide"], [model, "--size", "640x0"], [model, "--prepare", "9"],
                     [model, "--labels", os.path.join(tmp, "none.txt")], [model, "another.onnx", "third"],
                     ["--sample", model]):
            code, answer = run(*slip)
            check(code == 2 and answer.get("error"), f"{slip}: {code} {answer}")

        code, answer = run(model)
        check_eq((code, answer["status"], answer["message"]), (1, "error", f"cannot read {model}"), "no such file")
        with open(model, "w") as f:
            f.write("no model")
        code, answer = run(model)
        check(code == 1 and "This is no ONNX model" in answer["message"], f"a text: {code} {answer}")
        check_eq(os.listdir(tmp), ["helmet.onnx"], "nothing is written before the file is understood")

        # DeepStream's own; here it may be missing.
        code, answer = run("--sample", "--into", os.path.join(tmp, "mine"))
        if os.path.exists("/opt/nvidia/deepstream/deepstream/samples/configs/deepstream-app/config_infer_primary.txt"):
            check(code == 0 and os.path.exists(answer["settings"]) and answer["settings"] in answer["pipeline"], f"{code} {answer}")
        else:
            check(code == 1 and "needs NVIDIA DeepStream, which is not on this computer" in answer["message"], f"{code} {answer}")
    return finish("cli_model_test")


sys.exit(main())
