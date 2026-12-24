"""Exercise the SAC server with ALSA's built-in file and null PCMs."""

import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import time
import unittest


SAC = Path("sac").resolve()
# SAC binary record without optional spectra. The raw samples follow the header.
HEADER = struct.Struct("=iqfff17xi")


class CaptureTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

        # Feed stereo frames through stdin. Keep the pipe open after the last
        # frame so the null PCM cannot race ahead and fill the disk at EOF.
        config = self.root / "alsa.conf"
        config.write_text("""
pcm.test_input {
    type file
    slave.pcm { type null }
    file "/dev/null"
    infile 0
    format raw
}
""")
        self.env = dict(os.environ, ALSA_CONFIG_PATH=str(config))

    def test_missing_device(self):
        # A long comment must not stall parsing or hide the final setting.
        (self.root / "sac.conf").write_text(
            "   #" + "x" * 2000 + "\n  \nrealtime: true\naudiodev: missing\n")
        result = subprocess.run([SAC], cwd=self.root, env=self.env, timeout=5,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn("Cannot open ALSA capture device 'missing'", result.stderr)
        self.assertNotIn("Unknown meaning", result.stderr)

    def test_invalid_configuration(self):
        for setting in ("gain1: -1", "gain2: bad", "maxclients: invalid",
                        "audiodev:", "storedir:", "samprate: 16000oops"):
            with self.subTest(setting=setting):
                (self.root / "sac.conf").write_text(
                    f"realtime: true\naudiodev: missing\n{setting}")
                result = subprocess.run([SAC], cwd=self.root, env=self.env, timeout=5,
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode, 1)
                self.assertIn("ERROR: Line 3", result.stderr)

    def archive(self, name):
        files = sorted((self.root / name).glob("*/*/*/*"))
        return b"".join(path.read_bytes() for path in files)

    def test_stereo_integrations(self):
        port = 20000 + os.getpid() % 10000
        (self.root / "sac.conf").write_text(f"""realtime: true
audiodev: test_input
samprate: 12800
integtime: 25
storedir: data/
storeraw: true
rawstoredir: raw/
maxclients: 1
port: {port}""")
        # Each 25 ms integration spans two and a half 10 ms ALSA periods.
        # Vary the DC offsets to check block boundaries and DC removal.
        frames = 320
        blocks = [struct.pack("<hhhh", i - 1, 2 - i, i + 1, -2 - i) * (frames // 2)
                  for i in range(5)]
        pending = bytes(2560 * 4) + b"".join(blocks)  # Include startup discard.
        with subprocess.Popen([SAC], cwd=self.root, env=self.env,
                              stdin=subprocess.PIPE, stdout=subprocess.DEVNULL) as proc:
            try:
                os.set_blocking(proc.stdin.fileno(), False)
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline:
                    self.assertIsNone(proc.poll(), "SAC stopped during capture")
                    if pending:
                        try:
                            pending = pending[os.write(proc.stdin.fileno(), pending):]
                        except BlockingIOError:
                            pass
                    elif len(self.archive("data")) >= len(blocks) * HEADER.size:
                        try:
                            client = socket.create_connection(("127.0.0.1", port), timeout=3)
                            break
                        except ConnectionRefusedError:
                            pass  # The server starts on a separate thread.
                    time.sleep(0.01)
                else:
                    self.fail("Timed out waiting for capture and the SAC listener")

                # Polling after the latest timestamp must not return it again.
                # A range ending before the cache must also be empty.
                with client, client.makefile("rb") as replies:
                    records = self.archive("data")
                    stamps = [row[1] for row in HEADER.iter_unpack(records)]
                    for start, end in [(stamps[-1], 0), (stamps[0]-2, stamps[0]-1)]:
                        client.sendall(f"BETWEEN {start} {end} 0 0 0 0\n".encode())
                        self.assertEqual(replies.readline(), b"0\n")
                    start, end = stamps[0] - 1, stamps[2]
                    client.sendall(f"BETWEEN {start} {end} 0 0 0 0\n".encode())
                    count = sum(stamp <= end for stamp in stamps)
                    self.assertEqual(int(replies.readline()), count)
                    size = count * HEADER.size
                    self.assertEqual(replies.read(size), records[:size])
            finally:
                proc.terminate()

        timestamps = []
        for name in ("raw", "data"):
            records = self.archive(name)
            size = HEADER.size + (frames * 4 if name == "raw" else 0)
            self.assertEqual(len(records), len(blocks) * size)
            for index, block in enumerate(blocks):
                record = records[index * size:(index + 1) * size]
                length, stamp, cross, left, right, count = HEADER.unpack_from(record)
                self.assertEqual((length, cross, left, right), (size, -2, 1, 4))
                if name == "raw":
                    self.assertGreater(stamp, 0)
                    timestamps.append(stamp)
                    self.assertEqual(count, frames)
                    self.assertEqual(record[HEADER.size:], block)
                else:
                    self.assertEqual(stamp, timestamps[index])
                    self.assertEqual(count, 0)


if __name__ == "__main__":
    unittest.main()
