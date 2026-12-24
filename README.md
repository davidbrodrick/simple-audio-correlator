# Simple Audio Correlator (SAC)

SAC turns a Linux computer and a stereo sound card into a data recorder for
radio astronomy. Connect one receiver to monitor its power, or feed two
receivers into the left and right channels. With phase-coherent local
oscillators, the pair can act as a radio interferometer.

For each integration period, `sac` removes the DC offset, applies the channel
gains and measures the power in each input and their zero-lag cross-correlation.
It saves these measurements to disk and serves them over TCP. Clients can
inspect live observations, filter radio-frequency interference (RFI) and
combine observations from different days.

## Try the sample observations

You can try both examples without a sound card or a running SAC server.
You'll need GNU Make, a C++11 or newer compiler and gnuplot. On Debian or
Ubuntu, run `sudo apt install build-essential gnuplot-qt`. For a headless
machine, use `gnuplot-nox` in place of `gnuplot-qt`.

From the repository root, build the two tools with `make sacmon saciq`.

**Plot the receiver powers and fringes.** Open `fringes.png` to see how the
two receivers' power levels and their cross-correlation changed during the
[90 m baseline observation](testdata/).

```sh
./sacmon -F testdata/90m-I.dat -O fringes.png
```

**Combine the in-phase and quadrature observations.** Open `visibility.png`
to compare the two fringe patterns with the resulting amplitude and phase.

```sh
./saciq -i testdata/90m-I.dat -q testdata/90m-Q.dat -O visibility.png
```

Omit `-O` and its filename to open a plot window. Each run also replaces
its data files in the current directory. `sacmon` writes `data.out` and
`data.txt`, and `saciq` writes `complex.out` and `complex.txt`.

## Build the server

Use GNU Make, `g++` with C++11 or later, and the ALSA development files.
On Debian or Ubuntu, install them with

```sh
sudo apt install build-essential libasound2-dev python3
```

On Fedora, use

```sh
sudo dnf install make gcc-c++ alsa-lib-devel python3
```

From the repository root, build the server and run the capture checks.
The tests use Python 3 and work without a sound card.

```sh
make sac
make test-capture
```

## Start observing

Copy the [example configuration](sac.conf) and edit it for your receiver.
Set a writable, persistent `storedir` and your site's latitude and longitude.
The example requests 16,000 stereo frames per second and records one
measurement every 500 ms.

```sh
cp sac.conf observatory.conf
# Edit observatory.conf for your site.
./sac observatory.conf
```

**Upgrading from OSS?** Replace `audiodev: /dev/dsp` with an ALSA PCM name.
Use `default` for the system default or a device such as `hw:0,0` for direct
capture. The [server guide](doc/sac.md) covers device selection, raw audio
retention and serving an existing archive with `realtime: false`.

## Programs and guides

| Program | Purpose |
| --- | --- |
| [`sac`](doc/sac.md) | Capture, correlate, archive and serve observations on TCP port 31234 by default. |
| [`sacrt`](doc/sacrt.md) | Monitor one or more servers in real time. |
| [`sacmon`](doc/sacmon.md) | Load, filter, average and plot observations from a file or server. |
| [`saciq`](doc/saciq.md) | Combine in-phase and quadrature data into complex visibilities. |
| [`sacmkwav`](doc/sacmkwav.md) | Export stored raw samples as stereo WAVE audio. |
| `sacedit`, `sacmerge` | Edit observations interactively or merge datasets. |
| `sacforward` | Forward observations to a SAC proxy. |
| `sacsim`, `sacmodel`, `sacrotate` | Simulate fringes, estimate source positions and apply fringe stopping. |
| `sacriometer` | Compare radio absorption during solar flares with GOES X-ray data. |

Build any tool with `make` followed by its name. A full build with `make`
also needs GNU Fortran (`gfortran`) for `sacriometer`. Run `make test` for
the full suite, or `make test-data` and `make test-plots` to check those
components separately. The tests use Python 3 and run without a display.

## Plotting

The plotting tools launch `gnuplot` from your `PATH` at runtime. Each program
owns its window, so you can inspect archived observations with `sacmon`
while running [separate live monitors](doc/sacrt.md#independent-windows).
Use a graphical gnuplot installation for windows. You can select an
installed terminal with `GNUTERM`, for example `GNUTERM=x11`.

`sacmon`, `saciq` and `sacsim` select the output format from the filename
given to `-O`. They support PNG, SVG, PDF, PostScript (`.ps`) and GIF with
the corresponding gnuplot terminals. Legacy XWD export also needs
ImageMagick.

## Credits and licensing

David Brodrick wrote SAC. The [server source](src/sac.cc) and other SAC
sources specify the GNU General Public License, version 2. See the individual
source files for copyright notices and terms, including the separate notice
in [`chapman.for`](src/chapman.for). SAC comes with no warranty to the extent
permitted by law.
