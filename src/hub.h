#ifndef DMVINPUT_HUB_H
#define DMVINPUT_HUB_H

#include "dmvinput.h"
#include "dmosi.h"

#define DMVINPUT_HUB_MAGIC      0x564E5055      /* "VNPU" */
#define DMVINPUT_READER_MAGIC   0x564E5052      /* "VNPR" */

struct dmvinput_reader
{
    uint32_t            magic;
    struct dmvinput*    hub;
    struct dmvinput_reader* next;
    dmosi_semaphore_t   wakeup;         /**< Posted when events come: a waiting reader wakes */
    dmdrvi_key_event_t* events;         /**< The ring of the queue */
    uint32_t            first, count;
    bool                lost;           /**< Events went (the queue was full): OVERFLOW is the next one */
};

struct dmvinput
{
    uint32_t                magic;
    uint32_t                queue_size;
    dmosi_mutex_t           lock;
    struct dmvinput_reader* readers;
};

struct dmvinput* dmvinput_hub_create(uint32_t queue_size);
void dmvinput_hub_destroy(struct dmvinput* hub);
int dmvinput_hub_post(struct dmvinput* hub, const dmdrvi_key_event_t* events, size_t count);
struct dmvinput_reader* dmvinput_hub_reader_open(struct dmvinput* hub);
void dmvinput_hub_reader_close(struct dmvinput_reader* reader);
int dmvinput_hub_take(struct dmvinput_reader* reader, dmdrvi_key_events_t* out);
int dmvinput_hub_wait(struct dmvinput_reader* reader, const uint32_t* timeout_ms);

bool dmvinput_hub_valid(const struct dmvinput* hub);
bool dmvinput_reader_valid(const struct dmvinput_reader* reader);

#endif // DMVINPUT_HUB_H
