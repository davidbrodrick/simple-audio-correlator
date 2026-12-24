"""Exercise independent, concurrent sacrt and sacmon displays without a GUI."""

import os
from pathlib import Path
import re
import signal
import socket
import struct
import subprocess
import tempfile
import threading
import time
import unittest


def observations(count, power):
    """One second per SAC record, with a distinct first-channel level per site."""
    now = time.time_ns() // 1000
    record = struct.Struct("=iqfffffi5si")
    return b"".join(record.pack(record.size, now - i * 1000000, 3, power, 90,
                                0, 0, -1, b"     ", 0)
                    for i in reversed(range(count)))


def serve(listener, power):
    with listener.accept()[0] as client, client.makefile("rb") as requests:
        for query in requests:
            if query.startswith(b"LOCATION"):
                client.sendall(b"149 -30\n")
            elif query.startswith(b"BETWEEN"):
                # Return a minute of history, then one more sample per poll.
                count = 1 if query.split()[2] == b"0" else 60
                client.sendall(f"{count}\n".encode() + observations(count, power))


class LivePlotsTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        # Capture the complete command stream for each gnuplot process. A new
        # process per update would leave multiple logs for the same client.
        plotter = self.root / "gnuplot"
        plotter.write_text('#!/bin/sh\nexec cat > "$PLOT_LOG.$$"\n')
        plotter.chmod(0o755)
        listeners = []
        for host in ("127.0.0.1", "127.0.0.2"):
            try:
                listener = socket.create_server((host, 31234))
            except OSError as exc:
                self.skipTest(f"Cannot bind {host}:31234 ({exc})")
            self.addCleanup(listener.close)
            listeners.append(listener)
        for listener, power in zip(listeners, (101, 202)):
            threading.Thread(target=serve, args=(listener, power), daemon=True).start()

    def start(self, label, program, *args):
        env = dict(os.environ, PATH=f"{self.root}:{os.environ['PATH']}",
                   GNUTERM="dumb", PLOT_LOG=label)
        process = subprocess.Popen([Path(program).resolve(), *args], cwd=self.root,
                                   env=env, start_new_session=True,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.stop, process)
        return process

    @staticmethod
    def stop(process):
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait(timeout=3)

    def frames(self, label, count):
        deadline = time.monotonic() + 6
        while time.monotonic() < deadline:
            logs = list(self.root.glob(label + ".*"))
            if logs:
                self.assertEqual(len(logs), 1, f"{label} restarted gnuplot")
                frames = logs[0].read_text().split("unset multiplot")[:-1]
                if len(frames) >= count:
                    return logs[0].suffix, frames
            time.sleep(0.05)
        self.fail(f"Timed out waiting for {count} plots from {label}")

    def test_concurrent_plots(self):
        first = self.start("first", "sacrt", "-s", "127.0.0.1", "-u", "1")
        second = self.start("second", "sacrt", "-s", "127.0.0.2", "-u", "1")
        pid1, frames1 = self.frames("first", 2)
        pid2, frames2 = self.frames("second", 2)
        self.assertIn("127.0.0.1", frames1[0])
        self.assertIn("127.0.0.2", frames2[0])

        (self.root / "sample.dat").write_bytes(observations(60, 303))
        monitor = self.start("monitor", "sacmon", "-F", "sample.dat", "-R", "0", "-D")
        self.assertEqual(monitor.wait(timeout=5), 0)
        pid3, frames3 = self.frames("monitor", 1)
        self.assertEqual(len({pid1, pid2, pid3}), 3)

        self.assertIsNone(first.poll())
        self.stop(first)
        _, before = self.frames("second", 2)
        pid, after = self.frames("second", len(before) + 1)
        self.assertIsNone(second.poll())
        self.assertEqual(pid, pid2)
        # Each frame must replace its predecessor, retain its own site's
        # measurements and include the next sample from that site's poll.
        for frames, power in [(frames1, "101"), (after, "202"), (frames3, "303")]:
            for count, frame in enumerate(frames, start=60):
                markers = re.findall(r"\s(101|202|303)(?:\.0+)?(?=\s)", frame)
                self.assertEqual(markers, [power] * count)


if __name__ == "__main__":
    unittest.main()
