"""Test the Python host against a separately compiled C ABI v1 module."""
from pathlib import Path
import sys
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from gps_runtime import Detection, DetectionSummary, Frame, Pipeline, summarize_detections

LIB = Path(sys.argv.pop(1))


class Runtime(unittest.TestCase):
    def test_controls(self):
        with Pipeline(LIB) as pipe:
            self.assertFalse(pipe.supports_results)
            with self.assertRaises(NotImplementedError):
                pipe.process('sink_in', 'src_out', b'data')
            self.assertEqual(pipe.manifest.name, 'mock_pipeline')
            self.assertEqual(pipe.manifest.params[0].kind, 'double')
            self.assertEqual(pipe.manifest.ports[1].name, 'src_out')
            self.assertEqual(pipe.get_param('gain'), '1.0')
            pipe.set_param('gain', 0.25)
            self.assertEqual(pipe.get_param('gain'), '0.25')
            pipe.start()
            pipe.pause()
            pipe.start()
            self.assertEqual(pipe.metrics()['amp_0']['input_buffers'], 4)
            pipe.send_eos()
            pipe.wait_for_eos()
            pipe.stop()
        pipe.close()
        with self.assertRaises(RuntimeError):
            pipe.start()

    def test_owned_frames(self):
        with Pipeline(LIB) as pipe:
            pipe.start()
            with self.assertRaises(TimeoutError):
                pipe.read_frame("src_out", 1)
            with self.assertRaises(KeyError):
                pipe.push_frame("src_out", b"bad")
            pipe.push_frame("sink_in", b"old")
            data = bytearray(b"ab\0c")
            pipe.push_frame("sink_in", data, pts_ns=42, caps="application/x-demo")
            data[0] = 0
            frame = pipe.read_frame("src_out", 0)
            pipe.push_frame("sink_in", b"stale")
            pipe.stop()
            with self.assertRaises(TimeoutError):
                pipe.read_frame("src_out", 0)
        self.assertEqual((frame.data, frame.pts_ns, frame.caps), (b"ab\0c", 42, "application/x-demo"))

    def test_video(self):
        try:
            import numpy as np
        except ImportError:
            self.skipTest("NumPy not installed")
        with Pipeline(LIB) as pipe:
            pipe.start()
            for shape in [(8, 10, 3), (8, 10, 4), (8, 10)]:
                image = np.arange(np.prod(shape), dtype=np.uint8).reshape(shape)[:, ::2]
                pipe.push_frame("sink_in", image)
                frame = pipe.read_frame("src_out")
                np.testing.assert_array_equal(frame.numpy(), image)
                self.assertFalse(frame.numpy().flags.writeable)
            with self.assertRaises(ValueError):
                pipe.push_frame("sink_in", image.astype(np.float32))
            with self.assertRaises(ValueError):
                pipe.push_frame("sink_in", image, pixel_format="BGR")
            pipe.push_frame("sink_in", b"x", caps="video/x-raw,format=BGR,width=8,height=8")
            with self.assertRaises(ValueError):
                pipe.read_frame("src_out").numpy()

    def test_handlers(self):
        logs, frames = [], []
        with Pipeline(LIB, queue_size=2) as pipe:
            pipe.on_log(lambda level, msg: logs.append(msg))
            pipe.on_frame("src_out", frames.append)
            pipe.start()
            for data in (b"1", b"2", b"3"):
                pipe.push_frame("sink_in", data)
            self.assertFalse(frames)
            pipe.dispatch()
            self.assertEqual(logs, ["mock started"])
            self.assertEqual([f.data for f in frames], [b"2", b"3"])
            pipe.send_eos()
            self.assertEqual(list(pipe.frames("src_out", 1)), [])

    def test_delivery_stats_and_overflow(self):
        for size, expected in ((1, [99]), (8, list(range(92, 100))), (100, list(range(100)))):
            with Pipeline(LIB, queue_size=size) as pipe:
                pipe.start()
                for i in range(100):
                    pipe.push_frame("sink_in", bytes([i]))
                before = pipe.delivery_stats("src_out")
                self.assertEqual((before.produced, before.queued, before.dropped, before.consumed, before.cleared),
                                 (100, size, 100 - size, 0, 0))
                got = [pipe.read_frame("src_out", 0).data[0] for _ in range(size)]
                self.assertEqual(got, expected)
                after = pipe.delivery_stats("src_out")
                self.assertEqual(after.produced, after.queued + after.dropped + after.consumed + after.cleared)
                self.assertEqual(after.consumed, size)

        with Pipeline(LIB, queue_size=2, overflow="drop_newest") as pipe:
            pipe.start()
            for i in range(10):
                pipe.push_frame("sink_in", bytes([i]))
            got = [pipe.read_frame("src_out", 0).data[0] for _ in range(2)]
            self.assertEqual(got, [0, 1])
            pipe.push_frame("sink_in", b"x")
            pipe.stop()
            stats = pipe.delivery_stats()["src_out"]
            self.assertEqual((stats.produced, stats.queued, stats.dropped, stats.consumed, stats.cleared),
                             (11, 0, 8, 2, 1))

        with self.assertRaises(ValueError):
            Pipeline(LIB, overflow="invalid")

    def test_errors(self):
        with self.assertRaises(OSError):
            Pipeline(LIB.with_name('missing.so'))
        with Pipeline(LIB) as pipe:
            with self.assertRaises(KeyError):
                pipe.set_param('other', 2)
            with self.assertRaises(ValueError):
                pipe.set_param('gain', '1\0bad')
            with self.assertRaises(ValueError):
                pipe.wait_for_eos(-1)
            errors = []
            def other_thread():
                try:
                    pipe.start()
                except RuntimeError as exc:
                    errors.append(str(exc))
            thread = threading.Thread(target=other_thread)
            thread.start()
            thread.join()
            self.assertIn('owning thread', errors[0])

    def test_detection_summary(self):
        f1 = Frame(b'', 1000, 0, 'video/x-raw', 0, (
            Detection('car', 0.9, 1, 0, 10, 20, 30, 40, 2),
            Detection('person', 0.85, 2, 0, 50, 20, 15, 45, 0),
            Detection('car', 0.95, 3, 2, 5, 5, 25, 25, 2),
        ))
        f2 = Frame(b'', 2000, 0, 'video/x-raw', 0, (
            Detection('', 0.7, 4, 2, 1, 2, 3, 4, 7),
        ))
        f3 = Frame(b'', 3000, 0, 'video/x-raw', 0, ())
        summary = summarize_detections([f1, f2, f3])
        self.assertIsInstance(summary, DetectionSummary)
        self.assertEqual(summary.frames, 3)
        self.assertEqual(summary.detections, 4)
        self.assertEqual(summary.by_label, {'car': 2, 'person': 1, 'class_7': 1})
        self.assertEqual(set(summary.by_source.keys()), {0, 2})
        self.assertEqual(summary.by_source[0].frames, 1)
        self.assertEqual(summary.by_source[0].detections, 2)
        self.assertEqual(summary.by_source[0].last_pts_ns, 1000)
        self.assertEqual(summary.by_source[2].frames, 2)
        self.assertEqual(summary.by_source[2].detections, 2)
        self.assertEqual(summary.by_source[2].last_pts_ns, 2000)
        self.assertEqual(summary.by_source[2].by_label, {'car': 1, 'class_7': 1})
        summary.reset()
        self.assertEqual((summary.frames, summary.detections), (0, 0))
        self.assertEqual(summary.by_source, {})
        self.assertEqual(summary.by_label, {})


if __name__ == '__main__':
    unittest.main()
