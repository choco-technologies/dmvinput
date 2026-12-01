# API of the hub (`dmvinput.h`)

| function | |
|---|---|
| `dmvinput_create(queue_size)` / `dmvinput_destroy(hub)` | a hub (`0`: 64 events for a reader, at most 1024); destroy frees its readers |
| `dmvinput_post(hub, events, count)` | give the events to every reader, `-EINVAL` when one is not a key down/up (none is posted) |
| `dmvinput_reader_open(hub)` / `dmvinput_reader_close(reader)` | a reader sees what is posted after it was opened |
| `dmvinput_take(reader, out)` | what waits, oldest first, never blocks; the first event is `OVERFLOW` when some were lost |
| `dmvinput_wait(reader, timeout_ms)` | `0` when something waits, `-ETIMEDOUT` (`timeout_ms` NULL: no limit) |

The node (the driver of dmdrvi) is described in [configuration.md](configuration.md).
