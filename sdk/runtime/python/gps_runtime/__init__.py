"""Run trusted GstPipeStudio exports. Use a context manager on one control thread."""
from collections import deque
import ctypes as c
from dataclasses import dataclass
from queue import Empty, Full, Queue
import threading
import time
import weakref

from . import _abi, _video


@dataclass(frozen=True)
class Parameter:
    name: str
    element: str
    property: str
    kind: str
    default: str


@dataclass(frozen=True)
class Port:
    name: str
    direction: str
    caps: str


@dataclass(frozen=True)
class Manifest:
    name: str
    version: str
    params: tuple
    ports: tuple


def _text(value):
    return (value or b'').decode(errors='replace')


def _manifest(api):
    types = ('string', 'bool', 'int64', 'double')
    params = tuple(Parameter(_text(p.name), _text(p.element), _text(p.property),
                             types[p.kind], _text(p.default))
                   for p in api.params[:api.param_count]) if api.param_count else ()
    ports = tuple(Port(_text(p.name), 'src' if p.direction else 'sink', _text(p.caps))
                  for p in api.ports[:api.port_count]) if api.port_count else ()
    return Manifest(_text(api.name), _text(api.version), params, ports)


@dataclass(frozen=True)
class Detection:
    label: str
    confidence: float
    track_id: int
    source_id: int
    left: int
    top: int
    width: int
    height: int
    class_id: int = -1


@dataclass(frozen=True)
class Frame:
    data: bytes
    pts_ns: int
    duration_ns: int
    caps: str
    request_id: int = 0
    objects: tuple[Detection, ...] = ()

    def numpy(self):
        """Return a read-only NumPy view in the negotiated channel order."""
        return _video.unpack(self)


@dataclass(frozen=True)
class DeliveryStats:
    produced: int
    queued: int
    dropped: int
    consumed: int
    cleared: int


@dataclass
class SourceDetectionStats:
    source_id: int
    frames: int = 0
    detections: int = 0
    last_pts_ns: int = 0
    by_label: dict[str, int] = None

    def __post_init__(self):
        if self.by_label is None:
            self.by_label = {}


class DetectionSummary:
    """Per-source (camera) and per-class detection accounting for host apps."""

    def __init__(self):
        self.frames = 0
        self.detections = 0
        self.by_source: dict[int, SourceDetectionStats] = {}
        self.by_label: dict[str, int] = {}

    def observe(self, frame: Frame):
        self.frames += 1
        seen_sources = set()
        for det in frame.objects:
            self.detections += 1
            key = det.label if det.label else f'class_{det.class_id}'
            self.by_label[key] = self.by_label.get(key, 0) + 1
            src = self.by_source.get(det.source_id)
            if src is None:
                src = SourceDetectionStats(source_id=det.source_id)
                self.by_source[det.source_id] = src
            if det.source_id not in seen_sources:
                seen_sources.add(det.source_id)
                src.frames += 1
            src.detections += 1
            src.last_pts_ns = frame.pts_ns
            src.by_label[key] = src.by_label.get(key, 0) + 1

    def reset(self):
        self.frames = 0
        self.detections = 0
        self.by_source.clear()
        self.by_label.clear()


def summarize_detections(frames) -> DetectionSummary:
    summary = DetectionSummary()
    for frame in frames:
        summary.observe(frame)
    return summary


class _PortQueue:
    """Bounded, non-blocking producer queue with host delivery accounting."""

    def __init__(self, capacity, overflow):
        self._capacity = capacity
        self._overflow = overflow
        self._items = deque()
        self._cond = threading.Condition(threading.Lock())
        self._produced = 0
        self._dropped = 0
        self._consumed = 0
        self._cleared = 0

    def put(self, value):
        with self._cond:
            self._produced += 1
            if len(self._items) >= self._capacity:
                self._dropped += 1
                if self._overflow == 'drop_oldest':
                    self._items.popleft()
                    self._items.append(value)
            else:
                self._items.append(value)
            self._cond.notify_all()

    def get(self, timeout):
        deadline = time.monotonic() + timeout
        with self._cond:
            while not self._items:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise Empty
                self._cond.wait(remaining)
            self._consumed += 1
            return self._items.popleft()

    def get_matching(self, request_id, deadline):
        with self._cond:
            while True:
                while self._items:
                    frame = self._items.popleft()
                    if frame.request_id == request_id:
                        self._consumed += 1
                        return frame
                    self._cleared += 1
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise Empty
                self._cond.wait(remaining)

    def drain_nowait(self):
        with self._cond:
            items = list(self._items)
            self._items.clear()
            self._consumed += len(items)
            return items

    def clear(self):
        with self._cond:
            self._cleared += len(self._items)
            self._items.clear()

    def empty(self):
        with self._cond:
            return not self._items

    def stats(self):
        with self._cond:
            return DeliveryStats(self._produced, len(self._items),
                                 self._dropped, self._consumed, self._cleared)


def _latest(queue, value):
    # A slow reader must never block a native streaming thread.
    while True:
        try:
            queue.put_nowait(value)
            return
        except Full:
            try:
                queue.get_nowait()
            except Empty:
                pass


def _receiver(queue, extended):
    callback = _abi.ResultCallback if extended else _abi.FrameCallback

    @callback
    def receive(port, pointer, user):
        result = pointer.contents
        frame = result.frame if extended else result
        objects = ()
        if extended and result.count:
            objects = tuple(Detection(_text(d.label), d.confidence, d.track_id, d.source_id,
                                      d.left, d.top, d.width, d.height, d.class_id)
                            for d in result.objects[:result.count])
        queue.put(Frame(c.string_at(frame.data, frame.size) if frame.size else b"", frame.pts_ns,
                        frame.duration_ns, _text(frame.caps),
                        result.request_id if extended else 0, objects))
    return receive


def _destroy(library, api, handle, callbacks):
    # Keep the library loaded until the native destructor returns.
    api.destroy(handle)


def _encoded(value):
    if isinstance(value, bool):
        value = 'true' if value else 'false'
    if not isinstance(value, (int, float, str)):
        raise TypeError('Expected a string, number or bool')
    result = str(value).encode()
    if b'\0' in result:
        raise ValueError('Embedded NUL in parameter')
    return result


class Pipeline:
    def __init__(self, path, *, queue_size=1, metadata_only=False, overflow='drop_oldest'):
        if type(queue_size) is not int or queue_size < 1:
            raise ValueError("queue_size must be a positive integer")
        if overflow not in ('drop_oldest', 'drop_newest'):
            raise ValueError("overflow must be 'drop_oldest' or 'drop_newest'")
        self._owner = threading.current_thread()
        self._lib, api = _abi.load(path)
        self._api = api
        self._results = _abi.results(self._lib)
        if metadata_only and not self.supports_results:
            raise NotImplementedError('Re-export the pipeline to read metadata')
        self._next_request = 1
        self.manifest = _manifest(api)
        self.parameters = tuple(p.name for p in self.manifest.params)
        err = c.create_string_buffer(2048)
        self._handle = api.create(err, len(err))
        if not self._handle:
            raise RuntimeError(err.value.decode(errors='replace') or 'Cannot create pipeline')
        # Keep trampolines alive until destroy has joined every native thread.
        # They capture queues only, never this object or application callbacks.
        callbacks = []
        self._cleanup = weakref.finalize(self, _destroy, self._lib, api, self._handle, callbacks)
        self._frames = {}
        self._handlers = {}
        self._logs = Queue(64)
        self._log_handler = None
        try:
            for port in self.manifest.ports:
                if port.direction == 'src':
                    queue = self._frames[port.name] = _PortQueue(queue_size, overflow)
                    callbacks.append(_receiver(queue, self.supports_results))
                    args = (self._handle, port.name.encode(), callbacks[-1], None)
                    if self.supports_results:
                        self._results.subscribe(*args, int(metadata_only))
                    else:
                        self._function('set_frame_callback')(*args)
            if api.set_log_callback:
                logs = self._logs
                callbacks.append(_abi.LogCallback(lambda level, msg, _: _latest(logs, (level, _text(msg)))))
                api.set_log_callback(self._handle, callbacks[-1], None)
        except BaseException:
            self.close()
            raise

    def _active(self):
        if self._owner is not threading.current_thread():
            raise RuntimeError('Use the pipeline on its owning thread')
        if not self._cleanup.alive:
            raise RuntimeError('Pipeline is closed')
        return self._handle

    def __enter__(self):
        self._active()
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        if self._cleanup.alive:
            self._active()
            self._cleanup()
            self._frames.clear()
            self._handlers.clear()
            self._log_handler = None

    def _call(self, operation, *args):
        err = c.create_string_buffer(2048)
        if not self._function(operation)(self._active(), *args, err, len(err)):
            message = _text(err.value) or operation + ' failed'
            if operation == 'wait_for_eos' and message == 'Timed out waiting for EOS':
                raise TimeoutError(message)
            raise RuntimeError(message)

    def _function(self, name):
        fn = getattr(self._api, name)
        if not fn:
            raise NotImplementedError(name)
        return fn

    def set_param(self, name, value):
        if name not in self.parameters:
            raise KeyError(name)
        self._call('set_param', _encoded(name), _encoded(value))

    def get_param(self, name):
        if name not in self.parameters:
            raise KeyError(name)
        for size in (256, 4096, 65536, 1048576):
            buf = c.create_string_buffer(size)
            if not self._function('get_param')(self._active(), _encoded(name), buf, size):
                raise RuntimeError('Cannot read parameter')
            if len(buf.value) < size - 1:
                return buf.value.decode()
        raise ValueError('Parameter exceeds the 1 MiB read limit')

    def start(self):
        self._call('start')

    def pause(self):
        self._call('pause')

    def wait_for_eos(self, timeout_ms=5000):
        if type(timeout_ms) is not int or not 0 <= timeout_ms < 2**31:
            raise ValueError('Expected a nonnegative timeout in milliseconds')
        self._call('wait_for_eos', timeout_ms)

    def send_eos(self):
        if not self._function('send_eos')(self._active()):
            raise RuntimeError('Cannot send EOS')

    def stop(self):
        if not self._function('stop')(self._active()):
            raise RuntimeError('Cannot stop pipeline')
        for queue in self._frames.values():
            queue.clear()

    @property
    def supports_results(self):
        return self._results is not None

    def _input(self, port, data, pts_ns, caps, pixel_format):
        if not any(p.name == port and p.direction == 'sink' for p in self.manifest.ports):
            raise KeyError(port)
        if type(pts_ns) is not int or not 0 <= pts_ns < 2**64:
            raise ValueError('Expected a uint64 timestamp in nanoseconds')
        if not caps and hasattr(data, 'shape'):
            payload, caps = _video.pack(data, pixel_format)
        else:
            if pixel_format:
                raise ValueError('Use pixel_format with an array instead of explicit caps')
            payload = memoryview(data).tobytes()
        return port.encode(), payload, len(payload), pts_ns, _encoded(caps)

    def push_frame(self, port, data, *, pts_ns=0, caps='', pixel_format=None):
        self._call('push_frame', *self._input(port, data, pts_ns, caps, pixel_format))

    def process(self, input_port, output_port, data, *, timeout_ms=5000, pts_ns=0,
                caps='', pixel_format=None):
        """Use a dedicated one-to-one output. Only a matching marker can satisfy this call."""
        handle = self._active()
        if not self.supports_results:
            raise NotImplementedError('Re-export the pipeline to enable correlated results')
        if output_port not in self._frames:
            raise KeyError(output_port)
        if type(timeout_ms) is not int or not 0 <= timeout_ms < 2**31:
            raise ValueError('Expected a nonnegative timeout in milliseconds')
        args = self._input(input_port, data, pts_ns, caps, pixel_format)
        request = self._next_request
        if request >= 2**64 - 1:
            raise OverflowError('Reopen the pipeline to reset request IDs')
        self._next_request += 1
        err = c.create_string_buffer(2048)
        if not self._results.push(handle, *args, request, err, len(err)):
            raise RuntimeError(_text(err.value) or 'Cannot push frame')
        deadline = time.monotonic() + timeout_ms / 1000
        try:
            return self._frames[output_port].get_matching(request, deadline)
        except Empty:
            raise TimeoutError(f'No matching result on {output_port} for request {request}') from None

    def delivery_stats(self, port=None):
        """Return per-port DeliveryStats (produced, queued, dropped, consumed, cleared)."""
        self._active()
        if port is None:
            return {name: queue.stats() for name, queue in self._frames.items()}
        if port not in self._frames:
            raise KeyError(port)
        return self._frames[port].stats()

    def read_frame(self, port, timeout_ms=5000):
        """Return an owned frame. A full queue drops the oldest frame."""
        self._active()
        if type(timeout_ms) is not int or not 0 <= timeout_ms < 2**31:
            raise ValueError('Expected a nonnegative timeout in milliseconds')
        try:
            return self._frames[port].get(timeout=timeout_ms / 1000)
        except Empty:
            raise TimeoutError(f'No frame on {port}') from None

    def frames(self, port, timeout_ms=5000):
        """Iterate until EOS. Propagate errors and timeouts to the caller."""
        deadline = time.monotonic() + timeout_ms / 1000
        while True:
            try:
                frame = self.read_frame(port, min(timeout_ms, 50))
            except TimeoutError as timeout:
                try:
                    self.wait_for_eos(0)
                except TimeoutError:
                    if time.monotonic() >= deadline:
                        raise timeout from None
                    continue
                if self._frames[port].empty():
                    return
                continue
            yield frame
            deadline = time.monotonic() + timeout_ms / 1000

    def on_frame(self, port, handler):
        self._active()
        if port not in self._frames:
            raise KeyError(port)
        self._handlers[port] = handler

    def on_log(self, handler):
        self._active()
        self._log_handler = handler

    def dispatch(self):
        """Run pending handlers on the owner thread, once per queued event."""
        self._active()
        if self._log_handler is not None:
            for _ in range(self._logs.qsize()):
                if not self._cleanup.alive:
                    return
                try:
                    value = self._logs.get_nowait()
                except Empty:
                    break
                self._log_handler(*value)
        for name, handler in list(self._handlers.items()):
            if not self._cleanup.alive:
                return
            if handler is None:
                continue
            for value in self._frames[name].drain_nowait():
                if not self._cleanup.alive:
                    return
                handler(value)

    def metrics(self):
        result = _abi._Snapshot()
        if not self._function('get_metrics')(self._active(), c.byref(result)):
            raise RuntimeError('No metrics available')
        values = {}
        for i in range(result.count):
            row = result.elements[i]
            values[_text(row.element)] = {name: getattr(row, name) for name, _ in _abi._Row._fields_[1:]}
        return values
