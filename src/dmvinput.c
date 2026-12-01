#define DMOD_ENABLE_REGISTRATION    ON
#include "dmod.h"
#include "dmdrvi.h"
#include "dmini.h"
#include "dmvinput.h"
#include "hub.h"
#include <errno.h>
#include <string.h>

/*
 * dmvinput: a virtual input device (a keyboard that has no keys of its own).
 *
 * The node follows the keyboard part of the generic input interface of dmdrvi (DMDRVI_INPUT_TYPE_KEYBOARD, DMDRVI_IOCTL_INPUT_KEY_READ and
 * WAIT_EVENT): whoever reads it gets raw key events, nothing of what the keys mean - that is libinput's. The difference from a keyboard of
 * a chip is the other direction: write() of the node takes key events (a dmdrvi_key_events_t, or one dmdrvi_key_event_t) and they come out
 * of the node to every reader. A node that is only written (the on-screen keyboard) has no queue: a node becomes a reader with its first
 * KEY_READ, WAIT_EVENT or read(), and sees what is written from then on.
 *
 * It is created like any driver of dmdevfs, one section for each device (docs/configuration.md):
 *
 *   [vkbd0]
 *   driver_name=dmvinput
 *   friends_group=<the group of the display the keys are for>
 *   name=screen                     (what the device is called, 15 characters at most)
 *   layout=full                     (the layout of the keys that libinput uses: empty, an ordinary keyboard)
 *   queue_size=64                   (events a reader keeps)
 */

#define DMVINPUT_CONTEXT_MAGIC  0x44564E50      /* "DVNP" */
#define DEFAULT_NAME            "vinput"

/* ---- API: the hub ---- */

dmod_dmvinput_api_declaration(1.0, dmvinput_t, _create, ( uint32_t queue_size ))
{
    return dmvinput_hub_create(queue_size);
}

dmod_dmvinput_api_declaration(1.0, void, _destroy, ( dmvinput_t hub ))
{
    dmvinput_hub_destroy(hub);
}

dmod_dmvinput_api_declaration(1.0, int, _post, ( dmvinput_t hub, const dmdrvi_key_event_t* events, size_t count ))
{
    return dmvinput_hub_post(hub, events, count);
}

dmod_dmvinput_api_declaration(1.0, dmvinput_reader_t, _reader_open, ( dmvinput_t hub ))
{
    return dmvinput_hub_reader_open(hub);
}

dmod_dmvinput_api_declaration(1.0, void, _reader_close, ( dmvinput_reader_t reader ))
{
    dmvinput_hub_reader_close(reader);
}

dmod_dmvinput_api_declaration(1.0, int, _take, ( dmvinput_reader_t reader, dmdrvi_key_events_t* out ))
{
    return dmvinput_hub_take(reader, out);
}

dmod_dmvinput_api_declaration(1.0, int, _wait, ( dmvinput_reader_t reader, const uint32_t* timeout_ms ))
{
    return dmvinput_hub_wait(reader, timeout_ms);
}

/* ---- DMOD lifecycle ---- */

int dmod_init(const Dmod_Config_t* Config)
{
    (void)Config;
    return 0;
}

int dmod_deinit(void)
{
    return 0;
}

/* ---- DMDRVI interface: the node ---- */

struct dmdrvi_context
{
    uint32_t    magic;
    uint8_t     instance;
    char        name[DMDRVI_INPUT_NAME_MAX];
    char        layout[DMDRVI_INPUT_LAYOUT_MAX];
    dmvinput_t  hub;
};

/* An open node: a reader once it asked for events */
typedef struct
{
    dmvinput_reader_t reader;
} handle_t;

static bool is_valid_context(dmdrvi_context_t context)
{
    return context != NULL && context->magic == DMVINPUT_CONTEXT_MAGIC;
}

/* A text of the configuration that has to fit a field of the info of the node */
static int read_text(dmini_context_t ini, const char* key, const char* fallback, char* out, size_t size)
{
    const char* text = dmini_get_string(ini, NULL, key, fallback);
    if (strlen(text) >= size)
    {
        DMOD_LOG_ERROR("dmvinput: %s=%s is too long (%u characters at most)\n", key, text, (unsigned)size - 1u);
        return -EINVAL;
    }
    memcpy(out, text, strlen(text) + 1u);
    return 0;
}

static int read_config(dmdrvi_context_t context, dmini_context_t ini)
{
    context->instance = (uint8_t)dmini_get_int(ini, NULL, "instance", 0);
    int queue_size = dmini_get_int(ini, NULL, "queue_size", (int)DMVINPUT_QUEUE_DEFAULT);
    if (queue_size < 1 || queue_size > (int)DMVINPUT_QUEUE_MAX)
    {
        DMOD_LOG_ERROR("dmvinput: queue_size=%d is not 1..%u\n", queue_size, (unsigned)DMVINPUT_QUEUE_MAX);
        return -EINVAL;
    }
    int ret = read_text(ini, "name", DEFAULT_NAME, context->name, sizeof(context->name));
    if (ret == 0)
        ret = read_text(ini, "layout", "", context->layout, sizeof(context->layout));
    if (ret == 0)
    {
        context->hub = dmvinput_hub_create((uint32_t)queue_size);
        ret = (context->hub != NULL) ? 0 : -ENOMEM;
    }
    return ret;
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, dmdrvi_context_t, _create, ( dmini_context_t config, dmdrvi_dev_num_t* dev_num ))
{
    if (config == NULL || dev_num == NULL)
        return NULL;
    dmdrvi_context_t context = Dmod_Malloc(sizeof(struct dmdrvi_context));
    if (context == NULL)
        return NULL;
    memset(context, 0, sizeof(*context));
    context->magic = DMVINPUT_CONTEXT_MAGIC;
    if (read_config(context, config) != 0)
    {
        dmvinput_hub_destroy(context->hub);
        context->magic = 0;
        Dmod_Free(context);
        return NULL;
    }
    dev_num->flags = DMDRVI_NUM_MAJOR;
    dev_num->major = (dmdrvi_dev_id_t)context->instance;
    return context;
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, void, _free, ( dmdrvi_context_t context ))
{
    if (!is_valid_context(context))
        return;
    dmvinput_hub_destroy(context->hub);     /* (with the readers of the nodes that are still open: dmdevfs closes them first) */
    context->magic = 0;
    Dmod_Free(context);
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, void, _friend_changed, ( dmdrvi_context_t context, const dmdrvi_friend_info_t* info ))
{
    (void)context;
    (void)info;                             /* (no friends: it has no hardware) */
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, void*, _open, ( dmdrvi_context_t context, int flags, const dmdrvi_dev_num_t* dev_num ))
{
    (void)flags;
    (void)dev_num;
    if (!is_valid_context(context))
        return NULL;
    handle_t* handle = Dmod_Malloc(sizeof(*handle));
    if (handle != NULL)
        handle->reader = NULL;
    return handle;
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, void, _close, ( dmdrvi_context_t context, void* handle ))
{
    if (!is_valid_context(context) || handle == NULL)
        return;
    dmvinput_hub_reader_close(((handle_t*)handle)->reader);
    Dmod_Free(handle);
}

/* The reader of a node: made when it is first needed */
static dmvinput_reader_t reader_of(dmdrvi_context_t context, handle_t* handle)
{
    if (handle->reader == NULL)
        handle->reader = dmvinput_hub_reader_open(context->hub);
    return handle->reader;
}

static int key_read(dmdrvi_context_t context, handle_t* handle, dmdrvi_key_events_t* out)
{
    dmvinput_reader_t reader = reader_of(context, handle);
    return reader == NULL ? -ENOMEM : dmvinput_hub_take(reader, out);
}

static int wait_event(dmdrvi_context_t context, handle_t* handle, const uint32_t* timeout_ms)
{
    dmvinput_reader_t reader = reader_of(context, handle);
    return reader == NULL ? -ENOMEM : dmvinput_hub_wait(reader, timeout_ms);
}

/* read(): the events of KEY_READ, one dmdrvi_key_events_t */
dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, dmdrvi_ssize_t, _read, ( dmdrvi_context_t context, void* handle, void* buffer, size_t size, dmdrvi_offset_t offset ))
{
    if (!is_valid_context(context) || handle == NULL || buffer == NULL || size < sizeof(dmdrvi_key_events_t))
        return -EINVAL;
    int ret = key_read(context, handle, buffer);
    return ret != 0 ? ret : (dmdrvi_ssize_t)sizeof(dmdrvi_key_events_t);
}

/* write(): key events to give to the readers - one dmdrvi_key_events_t, or one dmdrvi_key_event_t */
dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, dmdrvi_ssize_t, _write, ( dmdrvi_context_t context, void* handle, const void* buffer, size_t size, dmdrvi_offset_t offset ))
{
    if (!is_valid_context(context) || handle == NULL || buffer == NULL)
        return -EINVAL;
    int ret;
    if (size == sizeof(dmdrvi_key_event_t))
        ret = dmvinput_hub_post(context->hub, buffer, 1u);
    else if (size == sizeof(dmdrvi_key_events_t) && ((const dmdrvi_key_events_t*)buffer)->count <= DMDRVI_KEY_MAX_EVENTS)
        ret = dmvinput_hub_post(context->hub, ((const dmdrvi_key_events_t*)buffer)->events, ((const dmdrvi_key_events_t*)buffer)->count);
    else
        ret = -EINVAL;
    return ret != 0 ? ret : (dmdrvi_ssize_t)size;
}

static int get_info(dmdrvi_context_t context, dmdrvi_input_info_t* info)
{
    if (info == NULL)
        return -EINVAL;
    memset(info, 0, sizeof(*info));
    memcpy(info->name, context->name, strlen(context->name) + 1u);
    info->type = DMDRVI_INPUT_TYPE_KEYBOARD;
    info->capabilities = DMDRVI_INPUT_CAP_KEYS | DMDRVI_INPUT_CAP_INTERRUPT;   /* (WAIT_EVENT sleeps, it does not poll) */
    memcpy(info->layout, context->layout, strlen(context->layout) + 1u);
    memcpy(info->module, "dmvinput", sizeof("dmvinput"));
    return 0;
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, int, _ioctl, ( dmdrvi_context_t context, void* handle, int command, void* arg ))
{
    if (!is_valid_context(context) || handle == NULL)
        return -EINVAL;
    switch (command)
    {
        case DMDRVI_IOCTL_INPUT_GET_INFO:
            return get_info(context, arg);
        case DMDRVI_IOCTL_INPUT_GET_STATE:
            return -ENOTSUP;                                /* a keyboard has events, not a state */
        case DMDRVI_IOCTL_INPUT_KEY_READ:
            return arg == NULL ? -EINVAL : key_read(context, handle, arg);
        case DMDRVI_IOCTL_INPUT_WAIT_EVENT:
            return wait_event(context, handle, arg);
        default:
            return -ENOTTY;
    }
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, int, _flush, ( dmdrvi_context_t context, void* handle ))
{
    (void)handle;
    return is_valid_context(context) ? 0 : -EINVAL;
}

dmod_dmdrvi_dif_api_declaration(2.0, dmvinput, int, _stat, ( dmdrvi_context_t context, const char* path, dmdrvi_stat_t* stat ))
{
    (void)path;
    if (!is_valid_context(context) || stat == NULL)
        return -EINVAL;
    stat->size = (dmdrvi_size_t)sizeof(dmdrvi_key_events_t);
    stat->mode = 0666;
    return 0;
}
