#include "dmod.h"
#include "hub.h"
#include <errno.h>
#include <string.h>

/* The functions of the hub that the API (dmvinput.c) makes public: they are here, as plain functions, and dmvinput.c is the only file that
 * registers anything. */

bool dmvinput_hub_valid(const struct dmvinput* hub)
{
    return hub != NULL && hub->magic == DMVINPUT_HUB_MAGIC;
}

bool dmvinput_reader_valid(const struct dmvinput_reader* reader)
{
    return reader != NULL && reader->magic == DMVINPUT_READER_MAGIC;
}

struct dmvinput* dmvinput_hub_create(uint32_t queue_size)
{
    if (queue_size == 0)
        queue_size = DMVINPUT_QUEUE_DEFAULT;
    if (queue_size > DMVINPUT_QUEUE_MAX)
        return NULL;
    struct dmvinput* hub = Dmod_Malloc(sizeof(*hub));
    if (hub == NULL)
        return NULL;
    memset(hub, 0, sizeof(*hub));
    hub->lock = dmosi_mutex_create(false);
    if (hub->lock == NULL)
    {
        Dmod_Free(hub);
        return NULL;
    }
    hub->magic = DMVINPUT_HUB_MAGIC;
    hub->queue_size = queue_size;
    return hub;
}

static void reader_free(struct dmvinput_reader* reader)
{
    reader->magic = 0;
    dmosi_semaphore_destroy(reader->wakeup);
    Dmod_Free(reader->events);
    Dmod_Free(reader);
}

void dmvinput_hub_destroy(struct dmvinput* hub)
{
    if (!dmvinput_hub_valid(hub))
        return;
    while (hub->readers != NULL)
    {
        struct dmvinput_reader* reader = hub->readers;
        hub->readers = reader->next;
        reader_free(reader);
    }
    hub->magic = 0;
    dmosi_mutex_destroy(hub->lock);
    Dmod_Free(hub);
}

static bool event_valid(const dmdrvi_key_event_t* event)
{
    return event->code != 0 && (event->action == DMDRVI_KEY_ACTION_DOWN || event->action == DMDRVI_KEY_ACTION_UP);
}

/* One event for one reader: a full queue loses its oldest event (and the reader is told) */
static void reader_push(struct dmvinput_reader* reader, uint32_t queue_size, const dmdrvi_key_event_t* event)
{
    if (reader->count == queue_size)
    {
        reader->first = (reader->first + 1u) % queue_size;
        reader->count--;
        reader->lost = true;
    }
    reader->events[(reader->first + reader->count) % queue_size] = *event;
    reader->count++;
}

int dmvinput_hub_post(struct dmvinput* hub, const dmdrvi_key_event_t* events, size_t count)
{
    if (!dmvinput_hub_valid(hub) || (events == NULL && count > 0))
        return -EINVAL;
    for (size_t i = 0; i < count; i++)
    {
        if (!event_valid(&events[i]))
            return -EINVAL;
    }
    uint32_t now = (uint32_t)Dmod_GetUptime();
    dmosi_mutex_lock(hub->lock);
    for (size_t i = 0; i < count; i++)
    {
        dmdrvi_key_event_t event = events[i];
        event.reserved = 0;
        if (event.time_ms == 0)
            event.time_ms = now;
        for (struct dmvinput_reader* r = hub->readers; r != NULL; r = r->next)
            reader_push(r, hub->queue_size, &event);
    }
    for (struct dmvinput_reader* r = hub->readers; count > 0 && r != NULL; r = r->next)
        (void)dmosi_semaphore_post(r->wakeup, 1);
    dmosi_mutex_unlock(hub->lock);
    return 0;
}

struct dmvinput_reader* dmvinput_hub_reader_open(struct dmvinput* hub)
{
    if (!dmvinput_hub_valid(hub))
        return NULL;
    struct dmvinput_reader* reader = Dmod_Malloc(sizeof(*reader));
    if (reader == NULL)
        return NULL;
    memset(reader, 0, sizeof(*reader));
    reader->events = Dmod_Malloc(hub->queue_size * sizeof(reader->events[0]));
    reader->wakeup = dmosi_semaphore_create(0, 1);
    if (reader->events == NULL || reader->wakeup == NULL)
    {
        reader_free(reader);
        return NULL;
    }
    reader->magic = DMVINPUT_READER_MAGIC;
    reader->hub = hub;
    dmosi_mutex_lock(hub->lock);
    reader->next = hub->readers;
    hub->readers = reader;
    dmosi_mutex_unlock(hub->lock);
    return reader;
}

void dmvinput_hub_reader_close(struct dmvinput_reader* reader)
{
    if (!dmvinput_reader_valid(reader))
        return;
    struct dmvinput* hub = reader->hub;
    dmosi_mutex_lock(hub->lock);
    for (struct dmvinput_reader** p = &hub->readers; *p != NULL; p = &(*p)->next)
    {
        if (*p == reader)
        {
            *p = reader->next;
            break;
        }
    }
    dmosi_mutex_unlock(hub->lock);
    reader_free(reader);
}

int dmvinput_hub_take(struct dmvinput_reader* reader, dmdrvi_key_events_t* out)
{
    if (!dmvinput_reader_valid(reader) || out == NULL)
        return -EINVAL;
    struct dmvinput* hub = reader->hub;
    memset(out, 0, sizeof(*out));
    dmosi_mutex_lock(hub->lock);
    if (reader->lost)
    {
        out->events[out->count].time_ms = (uint32_t)Dmod_GetUptime();
        out->events[out->count].action = DMDRVI_KEY_ACTION_OVERFLOW;
        out->count++;
        reader->lost = false;
    }
    while (reader->count > 0 && out->count < DMDRVI_KEY_MAX_EVENTS)
    {
        out->events[out->count++] = reader->events[reader->first];
        reader->first = (reader->first + 1u) % hub->queue_size;
        reader->count--;
    }
    dmosi_mutex_unlock(hub->lock);
    return 0;
}

static bool reader_pending(struct dmvinput_reader* reader)
{
    dmosi_mutex_lock(reader->hub->lock);
    bool pending = reader->count > 0 || reader->lost;
    dmosi_mutex_unlock(reader->hub->lock);
    return pending;
}

int dmvinput_hub_wait(struct dmvinput_reader* reader, const uint32_t* timeout_ms)
{
    if (!dmvinput_reader_valid(reader))
        return -EINVAL;
    uint64_t start = Dmod_GetUptime();
    int ret = 0;
    while (ret == 0 && !reader_pending(reader))
    {
        int32_t left = -1;
        if (timeout_ms != NULL)
        {
            uint64_t spent = Dmod_GetUptime() - start;
            left = (spent >= *timeout_ms) ? 0 : (int32_t)(*timeout_ms - spent);
        }
        if (dmosi_semaphore_wait(reader->wakeup, 1, left) != 0)
            ret = reader_pending(reader) ? 0 : -ETIMEDOUT;
    }
    return ret;
}
