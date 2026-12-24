# sacmkwav — Export raw samples as WAVE audio

`sacmkwav` reads recorded stereo samples from a SAC file or server. It
requires raw samples. Power and correlation measurements alone cannot
reconstruct the original waveform.

Build the utility from the repository root with `make sacmkwav`.

## Convert a local file

Use `-F` for the file path and `-r` for the original sampling rate in hertz.
Use the rate reported by the server at capture time.

```sh
./sacmkwav -F mydata.dat -r 44100
```

## Retrieve a time range from a server

The server must have [raw recording enabled](sac.md#keep-recent-raw-samples).
Check `storeraw`, `rawstoredir` and `maxrawage` if the requested interval is
unavailable. The server supplies the sample rate for network recordings.

Use `-T start end` with local times in `YYYY.MM.DD.hh:mm:ss` format. The
following example requests two hours of audio from `localhost`.

```sh
./sacmkwav -T 2003.8.30.12:30:00 2003.8.30.14:30:00
```

An end time of `0` requests 15 seconds from the start time. Use `-x` to
select a different server. Replace the example host and date with those of
your observation.

```sh
./sacmkwav -x simple.atnf.csiro.au -T 2003.8.30.12:30:00 0
```

A start time of `0` means the current time. To retrieve an earlier event,
give its start time explicitly.

## Combine recordings and save the results

Consecutive `-F` and `-T` arguments merge recordings in timestamp order.
Use inputs with the same sample rate. Other options separate requests.
Each successful request overwrites both outputs in the current directory.

| File | Contents |
| --- | --- |
| `data.wav` | Stereo WAVE audio for playback. |
| `data.out` | SAC records with raw samples for reprocessing. |

To recalculate the correlations, save the raw SAC file under another name
before opening it with [`sacmon`](sacmon.md), which writes its own `data.out`.

```sh
cp data.out event.dat
./sacmon -F event.dat
```

[All SAC programs](../README.md#programs-and-guides)
