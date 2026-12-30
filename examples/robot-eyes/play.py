"""Plays a pipeline until its end, Ctrl+C, or until its window is closed."""
import sys


def play(pipeline, look):
    """look(picture) is called with every picture, before it is shown. The address of a
    camera or a file may stand behind the program's name."""
    if len(sys.argv) > 1:
        pipeline.address = ",".join(sys.argv[1:])
    pipeline.on_objects(look)
    pipeline.start()
    try:
        pipeline.wait()
    except KeyboardInterrupt:
        pass
    except RuntimeError as problem:
        if "window was closed" not in str(problem):
            raise
    finally:
        pipeline.stop()
