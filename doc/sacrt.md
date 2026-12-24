# sacrt — Monitor live observations

`sacrt` polls one or more [SAC servers](sac.md) and plots the latest
measurements. Use it to follow an astronomical event, check telescope
performance or compare receivers at different sites.

## Build and run

Install the [plotting dependencies](../README.md#plotting) and
run the following from the repository root. This example shows the last
30 minutes of data from a local server, polls every 10 seconds and rescales
the graphs once a minute.

```sh
make sacrt
./sacrt -s localhost -t 0:30 -u 10 -r 60
```

For several sites, repeat `-s` and supply the hostname of each server.
The `-o` option separates the traces when receiver gains differ.

```sh
./sacrt -s localhost -s simple.atnf.csiro.au -o -LST
```

## Independent windows

Start each `sacrt` in its own terminal to give each interferometer a
separate window. Replace the example hostnames with your servers.

```sh
./sacrt -s east.example.org
```

```sh
./sacrt -s west.example.org
```

Each window shows its server name and updates in place. You can run
[`sacmon`](sacmon.md) at the same time. Press Ctrl+C in a monitor's
terminal to stop that monitor. The others keep updating.

## Options

| Option | Effect |
| --- | --- |
| `-s host` | Connect to a SAC server on TCP port 31234. Supply at least one server. |
| `-t HH:MM` | Set the time span of the graph. The default is one hour. |
| `-u seconds` | Set the polling interval. The default is 5 seconds. |
| `-r seconds` | Set the interval between graph rescales. The default is 30 seconds. |
| `-o` | Scale power levels to a common value and offset the traces vertically. |
| `-LST` | Show each site's local sidereal time using the longitude reported by its server. |

For a fixed time range or a file on disk, use [`sacmon`](sacmon.md).

## Author and license

Copyright David Brodrick 2001–2004. Send bug reports, patches and feature
requests to [brodrick@gmail.com](mailto:brodrick@gmail.com).

The [source](../src/sacrt.cc) specifies GNU GPL version 2. `sacrt` comes with
no warranty to the extent permitted by law.

[All SAC programs](../README.md#programs-and-guides)
