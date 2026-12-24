"""File-based regression tests for SAC data tools."""

from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import wave


RECORD = struct.Struct("=iqfffffi5si")


def sample(stamp, audio=b""):
    return RECORD.pack(RECORD.size + len(audio), stamp, 3, 1, 2, 0, 0,
                       -1, b"     ", len(audio) // 4) + audio


class ToolTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def invoke(self, program, *args, status=0):
        result = subprocess.run([Path(program).resolve(), *args], cwd=self.root,
                                capture_output=True, timeout=10)
        self.assertEqual(result.returncode, status, result.stderr)

    def test_merge_offsets(self):
        (self.root / "a").write_bytes(sample(100) + sample(130))
        (self.root / "b").write_bytes(sample(200) + sample(210))
        self.invoke("sacmerge", "-a", "-r", "-o", "a", "b")
        merged = (self.root / "data.out").read_bytes()
        self.assertEqual([row[1] for row in RECORD.iter_unpack(merged)], [0, 0, 10, 30])
        self.invoke("sacmerge", "-i", "0", "a", status=1)

    def test_recording(self):
        frames = struct.pack("<hhhh", 1, -2, 3, -4)
        (self.root / "raw data").write_bytes(sample(20, frames))
        (self.root / "earlier").write_bytes(sample(10, frames[::-1]))
        self.invoke("sacmkwav", "-r", "16000", "-F", "raw data", "-F", "earlier")
        with wave.open(str(self.root / "data.wav")) as recording:
            self.assertEqual(recording.getnchannels(), 2)
            self.assertEqual(recording.getsampwidth(), 2)
            self.assertEqual(recording.getframerate(), 16000)
            self.assertEqual(recording.readframes(4), frames[::-1] + frames)

    def test_missing_raw_samples(self):
        (self.root / "powers").write_bytes(sample(10))
        self.invoke("sacmkwav", "-F", "powers", "-r", "16000", status=1)
        self.assertFalse((self.root / "data.wav").exists())


if __name__ == "__main__":
    unittest.main()
