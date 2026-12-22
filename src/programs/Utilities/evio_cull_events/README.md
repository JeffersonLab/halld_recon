# evio_cull_events

`evio_cull_events` copies selected EVIO events from one or more input files
into a new EVIO file. It uses the DAQ `HDEVIO` reader and is useful for
extracting a small event sample or an individual event for debugging.

## Usage

```text
evio_cull_events [options] file1.evio [file2.evio ...]
```

Options are written with the value immediately after the option letter:

| Option | Description |
| --- | --- |
| `-oFILE` | Output filename. Default: `culled.evio`; `-e` and `-E` use `evtN.evio` and `EvtN.evio` by default. |
| `-sN` | Skip the first `N` EVIO events across the input files. Default: `0`. |
| `-kN` | Keep at most `N` events after skipping. Default: `1`. |
| `-eN` | Keep the event at one-based position `N` across the input files. |
| `-EN` | Keep the physics event with event number `N`. |
| `-bBYTES` | Initial event-buffer size in bytes. Default: `20000000`; the buffer grows if needed. |
| `-h` | Print the usage message. |

`-e` selects by position in the combined input stream, including non-physics
EVIO events. `-E` selects by physics event number. If an EVIO event contains a
range of physics event numbers, the whole containing EVIO event is written.

## Examples

Copy 50 events after skipping the first 100 across two files:

```sh
evio_cull_events -s100 -k50 -osample.evio run1.evio run2.evio
```

Extract the 25th EVIO event from the combined inputs. The default output name
is `evt25.evio`:

```sh
evio_cull_events -e25 run1.evio run2.evio
```

Extract physics event number 123456. The default output name is
`Evt123456.evio`:

```sh
evio_cull_events -E123456 run.evio
```

Use a 40 MB initial event buffer and keep up to 100 events:

```sh
evio_cull_events -b40000000 -k100 -ocopy.evio run.evio
```
