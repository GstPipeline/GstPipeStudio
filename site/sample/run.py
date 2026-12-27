from gps_runtime import Pipeline

with Pipeline("./libdemo.so") as pipe:
    pipe.start()
    pipe.wait_for_eos(timeout_ms=5000)
