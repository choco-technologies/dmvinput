#ifndef DMVINPUT_H
#define DMVINPUT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "dmod_types.h"
#include "dmdrvi_ioctl.h"
#include "dmvinput_defs.h"

/**
 * dmvinput - a virtual input device: key events written to its node come out of it to the readers of the node, as the events
 * of any keyboard (docs/architecture.md).
 *
 * The functions below are the hub that the node is made of; the node itself is a driver of dmdrvi (DIF dmvinput) and other modules
 * only need the node: open it, write(dmdrvi_key_events_t), and everything that reads input (inputd, libinput, dmview) gets the keys.
 * The hub is here so that it can be tested, and used by a module that wants to be a virtual input itself.
 */

/** Longest queue of a reader (events). */
#define DMVINPUT_QUEUE_MAX      1024u
/** The queue of a reader when the configuration does not say. */
#define DMVINPUT_QUEUE_DEFAULT  64u

/** The hub: the readers of the events posted to it. */
typedef struct dmvinput* dmvinput_t;

/** One that reads: it has a queue of its own of the events posted since it was opened. */
typedef struct dmvinput_reader* dmvinput_reader_t;

/**
 * Create a hub.
 *
 * @param queue_size  Events a reader keeps (1..DMVINPUT_QUEUE_MAX, 0: the default)
 * @return The hub, NULL when the size is wrong or there is no memory.
 */
dmod_dmvinput_api(1.0, dmvinput_t, _create, ( uint32_t queue_size ));

/** Destroy a hub with its readers (they must not be used afterwards). Safe to call with NULL. */
dmod_dmvinput_api(1.0, void, _destroy, ( dmvinput_t hub ));

/**
 * Post key events: every reader gets them, in this order. An event with time_ms 0 is stamped with the time of the posting.
 *
 * @return 0, -EINVAL when an event is not a key going down or up (nothing is posted then) or has the code 0.
 */
dmod_dmvinput_api(1.0, int, _post, ( dmvinput_t hub, const dmdrvi_key_event_t* events, size_t count ));

/** Open a reader: it sees what is posted from now on. NULL when there is no memory. */
dmod_dmvinput_api(1.0, dmvinput_reader_t, _reader_open, ( dmvinput_t hub ));

/** Close a reader. Safe to call with NULL. */
dmod_dmvinput_api(1.0, void, _reader_close, ( dmvinput_reader_t reader ));

/**
 * Take what waits for a reader, oldest first, never blocks. When its queue was full and events went, the first one is
 * DMDRVI_KEY_ACTION_OVERFLOW. out->count is 0 when nothing waits.
 *
 * @return 0, -EINVAL.
 */
dmod_dmvinput_api(1.0, int, _take, ( dmvinput_reader_t reader, dmdrvi_key_events_t* out ));

/**
 * Wait until something waits for a reader.
 *
 * @param timeout_ms  How long (ms), NULL: as long as it takes
 * @return 0 when something waits, -ETIMEDOUT, -EINVAL.
 */
dmod_dmvinput_api(1.0, int, _wait, ( dmvinput_reader_t reader, const uint32_t* timeout_ms ));

#endif // DMVINPUT_H
