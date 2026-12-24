# saciq — Calculate complex visibilities

`saciq` recovers the amplitude and phase of an interferometer signal from
two sets of fringes observed on the same baseline. Record the in-phase
data first. Then introduce a 90° phase shift between the receivers' local
oscillators, for example with a delay line, and record the quadrature data.

Use the same time basis for both files. For observations made on different
days, [`sacmon`](sacmon.md#combine-observations-from-different-days) can align
them by local sidereal time.

## Try the sample observations

Install the [plotting dependencies](../README.md#plotting)
and run these commands from the repository root.

```sh
make saciq
./saciq -i testdata/90m-I.dat -q testdata/90m-Q.dat
```

The program matches records by time, then plots the two fringe patterns,
visibility amplitude and phase. Each matched pair contributes one output
record at the midpoint of the two timestamps.

## Options

| Option | Effect |
| --- | --- |
| `-i file` | Read the in-phase fringes (I) from a SAC file. |
| `-q file` | Read the quadrature fringes (Q) from a SAC file. |
| `-bi value`, `-bq value` | Subtract a constant bias from I or Q before calculating the visibility. |
| `-p degrees` | Correct a known deviation from the nominal 90° phase separation. |
| `-f` | Reverse the sign of the output phases, as if the antennas were swapped. |
| `-O file` | Write the plot to a file, such as `visibility.png` or `visibility.ps`. |

## Output files

Each run replaces two files in the current directory.

- `complex.out` holds binary SAC records with amplitude and phase. Use this
  file with `sacrotate` for fringe stopping or `sacmodel` for source fitting.
- `complex.txt` contains three columns with time in seconds, amplitude and
  phase in degrees. The phase plot and binary records use radians.

[All SAC programs](../README.md#programs-and-guides)
