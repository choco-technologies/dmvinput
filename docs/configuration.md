# Configuration of a device

A device is a section of the configuration of dmdevfs (the same files as the ones of the other drivers, e.g. `board/<board>/*.ini`):

| key | default | |
|---|---|---|
| `driver_name` | | `dmvinput` |
| `driver_order` | | when it is created (after the display's group exists) |
| `friends_group` | | the group of the display the keys are for |
| `instance` | 0 | the major number of the node |
| `name` | `vinput` | what the device is called (`dmdrvi_input_info_t::name`, 15 characters at most) |
| `layout` | empty | the layout of the keys libinput uses (`dmdrvi_input_info_t::layout`; empty: an ordinary keyboard) |
| `queue_size` | 64 | events a reader keeps (1..1024) |

An example: `configs/examples/vkbd.ini`. The node is named after the driver and the instance, not after the section: `/dev/dmvinput0` for `instance=0`.

## The node

| call | |
|---|---|
| `write(buf, sizeof(dmdrvi_key_events_t))` | `count` events (at most 16) for the readers |
| `write(buf, sizeof(dmdrvi_key_event_t))` | one event |
| `read(buf, >= sizeof(dmdrvi_key_events_t))` / `DMDRVI_IOCTL_INPUT_KEY_READ` | what waits for this node, never blocks |
| `DMDRVI_IOCTL_INPUT_WAIT_EVENT` | wait until something waits (`const uint32_t*` ms, NULL: as long as it takes) |
| `DMDRVI_IOCTL_INPUT_GET_INFO` | the name, `KEYBOARD`, `KEYS`, the layout |

An event is a key going down or up (`action` 0 or 1) with a code that is not 0; `time_ms` 0 is stamped with the time of the write. A write with
a wrong event posts none of them and returns `-EINVAL`.
