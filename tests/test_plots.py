"""Check the SAC plotting commands against a real, headless gnuplot."""

import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


I = Path("testdata/90m-I.dat").resolve()
Q = Path("testdata/90m-Q.dat").resolve()
SITE = "149.56 -30.31 90 0 20 0"
RECORD = struct.Struct("=iq33x")  # SAC records without audio or spectra


class PlotTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def invoke(self, program, *args, status=0, commands="", **env):
        settings = dict(os.environ, GNUTERM="dumb")
        settings.update(env)
        result = subprocess.run([Path(program).resolve(), *args], cwd=self.root,
                                input=commands, text=True, capture_output=True,
                                env=settings, timeout=30)
        self.assertEqual(result.returncode, status, result.stderr[-1500:])
        return result

    def labels(self, filename):
        svg = ET.parse(self.root / filename)
        return ["".join(label.itertext()) for label in svg.iter("{http://www.w3.org/2000/svg}text")]

    def test_monitor(self):
        # Preserve spaces in both filenames and treat captions as literal text.
        source = self.root / "receiver I.dat"
        source.write_bytes(I.read_bytes())
        caption = "Observer's log_1"
        name = "fringe plot.svg"
        self.invoke("sacmon", "-F", source, "-w", "-comment", caption, "-O", name)
        labels = self.labels(name)
        for label in ("Input Powers", "Cross Correlation", caption):
            self.assertIn(label, labels)
        for name in ("data.out", "data.txt"):
            self.assertGreater((self.root / name).stat().st_size, 0)

    def test_panel_selection(self):
        self.invoke("sacmon", "-F", I, "-X", "-O", "single.svg")
        labels = self.labels("single.svg")
        self.assertIn("Cross Correlation", labels)
        self.assertNotIn("Input Powers", labels)
        self.invoke("sacmon", "-F", I, "-I", "10", "-F", Q, "-O", "compare.svg")
        labels = self.labels("compare.svg")
        self.assertEqual(labels.count("Input Powers"), 1)
        self.assertEqual(labels.count("Cross Correlation"), 2)

    def test_visibility(self):
        self.invoke("saciq", "-i", I, "-q", Q, "-O", "visibility.svg")
        labels = self.labels("visibility.svg")
        for label in ("Observed Fringe Patterns", "Amplitude", "Phase"):
            self.assertIn(label, labels)
        self.assertEqual(labels.count("Local Sidereal Time (Hours)"), 3)
        self.assertGreater((self.root / "complex.out").stat().st_size, 0)
        self.invoke("sacmon", "-C", "-F", "complex.out", "-O", "complex.svg")
        self.assertIn("Visibility Phase", self.labels("complex.svg"))

    def test_visibility_ties(self):
        # At equal distances choose the first I and last Q in file order.
        fmt = struct.Struct("=iqfffffi5si")

        def observation(t, power):
            return fmt.pack(fmt.size, t, power, 0, 0, 0, 0, -1, b"     ", 0)

        (self.root / "i").write_bytes(observation(10, 2) + observation(10, 3) +
                                      observation(20, 4))
        (self.root / "q").write_bytes(observation(15, 8) + observation(5, 9) +
                                      observation(15, 10))
        self.invoke("saciq", "-i", "i", "-q", "q", "-O", "tie.svg")
        row = fmt.unpack((self.root / "complex.out").read_bytes())
        self.assertEqual((row[1], row[3], row[4]), (12, 2, 10))

    def test_simulation(self):
        self.invoke("sacsim", SITE, "-s", "13 -43 1200", "-O", "simulation.png")
        self.assertTrue((self.root / "simulation.png").read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))
        records = RECORD.iter_unpack((self.root / "sim.out").read_bytes())
        self.assertEqual([stamp for _, stamp in records], list(range(0, 86400000000, 10000000)))

    def test_editor_redraw(self):
        result = self.invoke("sacedit", I, commands="z 2 3\no\nabort\n")
        self.assertEqual(result.stdout.count("Radiometer Outputs"), 3)
        self.assertFalse((self.root / "data.out").exists())

    def test_failed_export_preserves_previous_plot(self):
        previous = self.root / "plot.png"
        previous.write_bytes(b"previous")
        result = self.invoke("sacmon", "-F", I, "-O", previous, PATH=str(self.root), status=1)
        self.assertIn("gnuplot", result.stderr)
        self.assertEqual(previous.read_bytes(), b"previous")
        self.assertFalse(list(self.root.glob("plot.png.*")))

    def test_argument_errors(self):
        for program, *args in (("sacmon", "-F", I, "-O", "unknown.xyz"),
                               ("sacmon", "-T", "2025.02.31.12:00:00", "0"),
                               ("sacrt", "-s"), ("saciq", "-p"),
                               ("sacsim", SITE, "-s", "13 91 1200")):
            with self.subTest(program=program, args=args):
                self.invoke(program, *args, status=1)


if __name__ == "__main__":
    unittest.main()
