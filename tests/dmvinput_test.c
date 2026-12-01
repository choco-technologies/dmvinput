#define DMOD_ENABLE_REGISTRATION ON
#include "dmod_test.h"
#include "dmvinput.h"
#include <string.h>

static dmvinput_t g_hub = NULL;

static dmdrvi_key_event_t key(uint16_t code, bool down, uint32_t time_ms)
{
    dmdrvi_key_event_t event;
    memset(&event, 0, sizeof(event));
    event.code = code;
    event.action = down ? DMDRVI_KEY_ACTION_DOWN : DMDRVI_KEY_ACTION_UP;
    event.time_ms = time_ms;
    return event;
}

void dmod_test_setup(void)
{
    g_hub = dmvinput_create(4);
}

void dmod_test_teardown(void)
{
    dmvinput_destroy(g_hub);
    g_hub = NULL;
}

DMOD_TEST_STEP(a_hub_is_created_with_a_sensible_queue)
{
    DMOD_TEST_EXPECT_NOT_NULL(g_hub);
    dmvinput_t standard = dmvinput_create(0);                       /* 0: the default */
    DMOD_TEST_EXPECT_NOT_NULL(standard);
    dmvinput_destroy(standard);
    DMOD_TEST_EXPECT_NULL(dmvinput_create(DMVINPUT_QUEUE_MAX + 1u));
    dmvinput_destroy(NULL);                                         /* must not crash */
}

DMOD_TEST_STEP(a_reader_gets_what_is_posted_after_it_was_opened)
{
    dmdrvi_key_event_t before = key(DMDRVI_KEY_A, true, 5);
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, &before, 1), 0);       /* nobody reads: nobody keeps it */
    dmvinput_reader_t reader = dmvinput_reader_open(g_hub);
    DMOD_TEST_EXPECT_NOT_NULL(reader);
    dmdrvi_key_event_t pair[2] = { key(DMDRVI_KEY_A, true, 10), key(DMDRVI_KEY_A, false, 20) };
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, pair, 2), 0);

    dmdrvi_key_events_t out;
    DMOD_TEST_EXPECT_EQ(dmvinput_take(reader, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 2u);
    DMOD_TEST_EXPECT_EQ(out.events[0].code, DMDRVI_KEY_A);
    DMOD_TEST_EXPECT_EQ(out.events[0].action, DMDRVI_KEY_ACTION_DOWN);
    DMOD_TEST_EXPECT_EQ(out.events[1].action, DMDRVI_KEY_ACTION_UP);
    DMOD_TEST_EXPECT_EQ(out.events[1].time_ms, 20u);
    DMOD_TEST_EXPECT_EQ(dmvinput_take(reader, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 0u);                             /* taken: nothing waits */
    dmvinput_reader_close(reader);
}

DMOD_TEST_STEP(every_reader_has_a_queue_of_its_own)
{
    dmvinput_reader_t first = dmvinput_reader_open(g_hub);
    dmvinput_reader_t second = dmvinput_reader_open(g_hub);
    dmdrvi_key_event_t event = key(DMDRVI_KEY_ENTER, true, 1);
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, &event, 1), 0);
    dmdrvi_key_events_t out;
    DMOD_TEST_EXPECT_EQ(dmvinput_take(first, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 1u);
    dmvinput_reader_close(first);                                   /* the other one keeps its event */
    DMOD_TEST_EXPECT_EQ(dmvinput_take(second, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 1u);
    dmvinput_reader_close(second);
}

DMOD_TEST_STEP(an_event_without_a_time_is_stamped)
{
    dmvinput_reader_t reader = dmvinput_reader_open(g_hub);
    dmdrvi_key_event_t event = key(DMDRVI_KEY_SPACE, true, 0);
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, &event, 1), 0);
    dmdrvi_key_events_t out;
    DMOD_TEST_EXPECT_EQ(dmvinput_take(reader, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 1u);
    DMOD_TEST_EXPECT_TRUE(out.events[0].time_ms != 0u);
    dmvinput_reader_close(reader);
}

DMOD_TEST_STEP(a_full_queue_loses_the_oldest_and_says_so)
{
    dmvinput_reader_t reader = dmvinput_reader_open(g_hub);         /* 4 events */
    for (uint16_t i = 0; i < 6; i++)
    {
        dmdrvi_key_event_t event = key((uint16_t)(DMDRVI_KEY_A + i), true, 1u + i);
        DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, &event, 1), 0);
    }
    dmdrvi_key_events_t out;
    DMOD_TEST_EXPECT_EQ(dmvinput_take(reader, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 5u);                             /* OVERFLOW and the last four */
    DMOD_TEST_EXPECT_EQ(out.events[0].action, DMDRVI_KEY_ACTION_OVERFLOW);
    DMOD_TEST_EXPECT_EQ(out.events[1].code, DMDRVI_KEY_A + 2);
    DMOD_TEST_EXPECT_EQ(out.events[4].code, DMDRVI_KEY_A + 5);
    DMOD_TEST_EXPECT_EQ(dmvinput_take(reader, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 0u);
    dmvinput_reader_close(reader);
}

DMOD_TEST_STEP(a_bad_event_posts_nothing)
{
    dmvinput_reader_t reader = dmvinput_reader_open(g_hub);
    dmdrvi_key_event_t events[2] = { key(DMDRVI_KEY_A, true, 1), key(0, true, 2) };
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, events, 2), -22);      /* -EINVAL: the second has no key */
    events[1] = key(DMDRVI_KEY_A + 1, true, 2);
    events[1].action = DMDRVI_KEY_ACTION_OVERFLOW;                  /* a reader does not get an overflow from a writer */
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, events, 2), -22);
    DMOD_TEST_EXPECT_EQ(dmvinput_post(NULL, events, 1), -22);
    dmdrvi_key_events_t out;
    DMOD_TEST_EXPECT_EQ(dmvinput_take(reader, &out), 0);
    DMOD_TEST_EXPECT_EQ(out.count, 0u);
    dmvinput_reader_close(reader);
}

DMOD_TEST_STEP(waiting_ends_when_something_waits_or_the_time_is_up)
{
    dmvinput_reader_t reader = dmvinput_reader_open(g_hub);
    uint32_t none = 0, some = 30;
    DMOD_TEST_EXPECT_EQ(dmvinput_wait(reader, &none), -110);        /* -ETIMEDOUT: nothing waits */
    DMOD_TEST_EXPECT_EQ(dmvinput_wait(reader, &some), -110);
    dmdrvi_key_event_t event = key(DMDRVI_KEY_A, true, 1);
    DMOD_TEST_EXPECT_EQ(dmvinput_post(g_hub, &event, 1), 0);
    DMOD_TEST_EXPECT_EQ(dmvinput_wait(reader, &none), 0);           /* it waits already: no wait at all */
    DMOD_TEST_EXPECT_EQ(dmvinput_wait(reader, NULL), 0);            /* (no timeout: it would not come back if nothing waited) */
    dmvinput_reader_close(reader);
    DMOD_TEST_EXPECT_EQ(dmvinput_wait(NULL, &none), -22);
}

DMOD_TEST_STEP(a_hub_that_goes_takes_its_readers_with_it)
{
    dmvinput_reader_t reader = dmvinput_reader_open(g_hub);
    DMOD_TEST_EXPECT_NOT_NULL(reader);
    dmvinput_destroy(g_hub);                                        /* the reader is freed with it (no leak, no double free at teardown) */
    g_hub = NULL;
}
