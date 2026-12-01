# Architecture

```
 a writer (the keyboard app, a test, a network keyboard)          readers (inputd -> libinput -> dmview -> the focused application)
        │ write(dmdrvi_key_events_t)                                       ▲ WAIT_EVENT / KEY_READ
        ▼                                                                  │
   /dev/dmvinput0  ── dmvinput (DIF of dmdrvi) ── hub: a queue for every reader ┘
```

dmvinput is two layers:

- **The hub** (`hub.c`, the API of `dmvinput.h`): a list of readers, each with a queue of its own. `post` gives the events to every reader and
  wakes the ones that wait; a reader that falls behind loses its **oldest** events and is told (the first event it takes is
  `DMDRVI_KEY_ACTION_OVERFLOW`, as with a chip driver). Plain code with a lock - it is what the host tests run.
- **The node** (`dmvinput.c`): the driver of `dmdrvi` (DIF `dmvinput`, type `DMDRVI_INPUT_TYPE_KEYBOARD`). A device is a section of the
  configuration of dmdevfs; its node is `/dev/dmvinput<instance>`.

## Who is a reader

A node that is only written has no queue: an open node becomes a reader with its first `KEY_READ`, `WAIT_EVENT` or `read()`, and sees what is
posted from then on (what was posted before, nobody kept - the same as a chip driver, which throws away what the chip kept before the first
node is opened). So the writer of the on-screen keyboard does not collect the keys it writes, and a reader that starts late does not get the
keys of minutes ago.

## What is not here

- **What the keys mean.** The node reports raw keys (USB HID usages, going down and up) and nothing else: shift, alt, the layer of a language,
  repeating a key are libinput's. A writer that has a layout (the on-screen keyboard) posts the modifiers as keys before the key.
- **Where the keys go.** The group of the device (`friends_group`) says which display they are for: dmview gives the events of the inputs of a
  group to the display of that group.
- **Permissions.** Any module that can open the node can type. A node for a display is as safe as the display.
