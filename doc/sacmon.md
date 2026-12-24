# sacmon — Plot and process observations

`sacmon` reads SAC data from files or a server, filters radio-frequency
interference (RFI) and averages measurements. Use it to inspect a single
observation, compare two time ranges or combine several days of data.

## Try a sample file

Install the [plotting dependencies](../README.md#plotting) and
run the following from the repository root.

```sh
make sacmon
./sacmon -F testdata/90m-I.dat
```

The upper panel shows power in each receiver. The lower panel shows their
cross-correlation. Dots show the input data and lines show the processed
measurements. The axes scale to the processed data.

**Save previous results before running the program again.** Each dataset
replaces `data.out` (binary SAC records) and `data.txt` (time in seconds,
power 1, power 2 and cross-power) in the current directory. With multiple
datasets, the files contain the last processed set. Use separate working
directories for concurrent `sacmon` runs if you want to keep both sets of
files. Live `sacrt` monitors do not write these files.

## Load observations

Use `-F file` to read a local file. If it includes raw samples, `sacmon`
recalculates the correlations. Use `-T start end` to query a [SAC
server](sac.md) on TCP port 31234. The host defaults to `localhost`.
Specify dates in the client's local time using `YYYY.MM.DD.hh:mm:ss`.

| Command | Data requested |
| --- | --- |
| `./sacmon -T 0 0` | The last 24 hours from the local server. |
| `./sacmon -T 2003.8.30.12:30:00 2003.8.30.14:30:00` | Two hours beginning at 12:30. |
| `./sacmon -T 2003.8.30.12:30:00 0` | The 24 hours beginning at the specified time. |
| `./sacmon -x simple.atnf.csiro.au -T 0 0` | The last 24 hours from the named server. |

A start time of `0` means 24 hours ago. An end time of `0` means 24 hours
after the start. For a remote server, `sacmon` usually requests server-side
filtering and averaging to reduce network traffic. Use `-R 0` to preserve
the original time resolution.

### Merge or compare datasets

Consecutive `-F` and `-T` options merge records in timestamp order before
filtering and averaging. Use the same time basis for all inputs. Mixing
absolute timestamps and local sidereal times can produce misleading results.

```sh
./sacmon -F /tmp/data.dat -T 0 0
```

To compare two datasets in separate cross-correlation panels, put another
option between the requests. In this example, the 10-second integration
applies to both datasets.

```sh
./sacmon -T 0 0 -I 10 -F /tmp/ref.dat
```

## Filter interference and average measurements

By default, `sacmon` checks both inputs for spikes and periods of elevated
power. It averages the remaining measurements over 30 seconds. Short bursts
can be real signals, especially during solar flares. Compare the result with
`-R 0` before choosing filtering settings.

| Option | Effect |
| --- | --- |
| `-R 0` | Skip local filtering and averaging, and disable remote preprocessing. |
| `-S 2.0` | In the final pass, flag points more than two standard deviations above the local mean. Lower values reject more points. The default is 1.2. |
| `-N 1` | Reject noisy intervals where the local standard deviation exceeds 5% of the mean. Any nonzero value enables the same threshold. The default is off. |
| `-I 120` | Average retained measurements over 120 seconds. |
| `-r file` | Fit both input levels to the first channel of a reference file and rescale the cross-power. Use a reference with matching timestamps. |

For example, filter short spikes and show two-minute averages from the
22 m baseline.

```sh
./sacmon -F testdata/22m-I.dat -S 2.0 -I 120 -L
```

## Choose what to plot

| Option | Effect |
| --- | --- |
| `-noX` | Show both receiver powers only. |
| `-1`, `-2` | Show only the selected receiver. |
| `-X` | Show only the cross-correlation. |
| `-C` | Show visibility amplitude and phase for complex data, such as [`saciq`](saciq.md) output. |
| `-L`, `-D` | Show only processed data, as lines or dots respectively. |
| `-max value` | Set the upper limit of the receiver power axis. |
| `-minX value`, `-maxX value` | Set the lower and upper limits of the cross-correlation axis. |
| `-w` | Use a white background. |
| `-comment "text"` | Add a caption to the plot. |
| `-O file` | Save a plot to a file such as `fringes.png` or `fringes.ps`. |

To save the cross-correlation plot as PostScript, run

```sh
./sacmon -F testdata/90m-I.dat -X -O /tmp/fringes.ps
```

## Combine observations from different days

By default, the time axis shows elapsed hours. Use `-LST` to convert
observations to local sidereal time (LST) so that the same sky positions
line up across days. For network data, the client asks the server for its
longitude. For files with absolute timestamps, supply the site longitude in
degrees east using `-l`, or enter it when prompted.

```sh
./sacmon -F mydata.dat -LST -l 149.9
```

To combine observations from the same baseline, process each day separately
and preserve its output. Replace the dates with days in your archive.

```sh
./sacmon -T 2003.3.2.0:0:0 0 -N 1 -S 1.0 -I 10 -LST
cp data.out /tmp/2ndMarch.dat
./sacmon -T 2003.3.3.0:0:0 0 -N 1 -S 1.0 -I 10 -LST
cp data.out /tmp/3rdMarch.dat
```

Merge the two files in sidereal time. Measurements from one day can fill
gaps left by interference on another. Averaging overlapping observations can
improve the signal-to-noise ratio.

```sh
./sacmon -F /tmp/2ndMarch.dat -F /tmp/3rdMarch.dat -I 10 -LST
cp data.out /tmp/Combined.dat
```

## Author and license

Copyright David Brodrick 2001–2004. Send bug reports, patches and feature
requests to [brodrick@gmail.com](mailto:brodrick@gmail.com).

The [source](../src/sacmon.cc) specifies GNU GPL version 2. `sacmon` comes
with no warranty to the extent permitted by law.

[All SAC programs](../README.md#programs-and-guides)
