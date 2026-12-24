# sac — Capture and archive radio observations

The `sac` server measures receiver power and the zero-lag cross-correlation
between the left and right channels of a stereo sound card. A single receiver
is enough for power measurements. For interferometry, connect two receivers
with phase-coherent local oscillators to the two inputs.

## Build and run

Install the [Linux build dependencies](../README.md#build-the-server),
including the ALSA development files. Run the following from the repository
root.

```sh
make sac
./sac
```

With no arguments, `sac` reads `sac.conf` in the current directory. Edit the
[example configuration](../sac.conf) before collecting observations. To use
a different file, pass its path as the only argument.

```sh
./sac /etc/sac.conf
```

The configuration has one `keyword: value` entry per line. Start comments
with `#`. Paths and device names must fit in a single whitespace-free token.

## Select an ALSA capture device

SAC uses ALSA PCM capture. If you have an older OSS configuration, replace
the `/dev/dsp` path in `audiodev` with an ALSA PCM name. With `alsa-utils`
installed, `arecord -l` lists capture hardware and `arecord -L` lists PCM
names.

| Example `audiodev` | When to use it |
| --- | --- |
| `default` | Use the system's configured input. This is the default when the keyword is omitted. |
| `hw:0,0` | Capture directly from card 0, device 0. The hardware must support the required format and channels. |
| `plughw:0,0` | Let ALSA convert sample formats or rates for card 0, device 0. |

SAC reads interleaved, signed 16-bit little-endian stereo samples. It requests
the configured sample rate and uses the rate ALSA supplies, which may differ
on some hardware. Check the rate printed at startup. Select a rate at least
twice the bandwidth of the signal you want to measure.

At startup the server discards 2,560 stereo frames to let the sound card
settle. If ALSA reports a recoverable overrun during capture, SAC discards
the incomplete integration and starts a new one with a fresh timestamp.

The following settings request 8,000 frames per integration at 16 kHz. Each
frame contains one sample from each receiver.

```text
realtime: true
audiodev: default
samprate: 16000
integtime: 500
gain1: 1.0
gain2: 1.0
```

- `samprate` is in hertz, from 4,000 to 48,000.
- `integtime` is the duration of one measurement, from 1 to 5,000 milliseconds.
- `gain1` and `gain2` are power calibration factors. Leave both at `1.0`
  for unity gain.
- `latitude` and `longitude` are in degrees, positive north and east.
  Clients use the longitude to convert timestamps to local sidereal time.

## Store and serve measurements

Set `storedir` to a writable directory on persistent storage. The example
uses `/tmp/`, which may be cleared at reboot. SAC groups records by UTC minute
under `YYYY/MM/DD/HHMM`. It accepts TCP connections on `port` (31234 by
default), up to the limit set by `maxclients`.

To serve an existing SAC archive without opening an audio device, use
`realtime: false` and point `storedir` at the archive root. Use
[`sacmon`](sacmon.md) to query a time range or [`sacrt`](sacrt.md) to follow
a live server.

## Keep recent raw samples

The main archive stores the measurements. To keep the underlying audio for
later analysis, create a separate writable directory and enable a rolling
archive.

```text
storeraw: true
rawstoredir: /var/lib/sac/raw/
maxrawage: 86400
```

**Use separate directories for `storedir` and `rawstoredir`.** SAC removes
old raw files as it writes new data. `maxrawage` is measured in seconds,
from 60 to 604800. The example keeps a day of raw samples. At 16 kHz, the
stereo samples alone require about 5.5 GB per day. Use
[`sacmkwav`](sacmkwav.md) to extract audio before it expires.

## Author and license

Copyright David Brodrick 2001–2004. Send bug reports, patches and feature
requests to [brodrick@gmail.com](mailto:brodrick@gmail.com).

The [source](../src/sac.cc) specifies GNU GPL version 2. `sac` comes with
no warranty to the extent permitted by law.

[All SAC programs](../README.md#programs-and-guides)
