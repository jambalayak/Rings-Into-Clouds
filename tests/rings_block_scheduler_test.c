/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/rings_block_scheduler.h"
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static void merge_external_and_marbles(void)
{
    ric_rings_event_scheduler_t events;
    ric_rings_block_scheduler_t block = {0};
    uint32_t n;
    uint8_t strum, sources;
    ric_rings_event_scheduler_init(&events, 100u);
    CHECK(ric_rings_event_schedule(&events, 105u, MARBLES_TRIGGER_MASK_T1));
    CHECK(ric_rings_event_schedule(&events, 129u, MARBLES_TRIGGER_MASK_T2));
    CHECK(ric_rings_event_schedule(&events, 130u, MARBLES_TRIGGER_MASK_T1));
    CHECK(ric_rings_event_schedule(&events, 130u, MARBLES_TRIGGER_MASK_T2));
    CHECK(ric_rings_block_begin(&block, &events, 60u, 1u));

    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 5u && strum == 1u && sources == 0u);
    CHECK(ric_rings_block_commit(&block, n));

    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 24u && strum == 1u && sources == MARBLES_TRIGGER_MASK_T1);
    CHECK(ric_rings_block_commit(&block, n));

    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 1u && strum == 1u && sources == MARBLES_TRIGGER_MASK_T2);
    CHECK(ric_rings_block_commit(&block, n));

    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 24u && strum == 1u);
    CHECK(sources == (MARBLES_TRIGGER_MASK_T1 | MARBLES_TRIGGER_MASK_T2));
    CHECK(ric_rings_block_commit(&block, n));

    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 6u && strum == 0u && sources == 0u);
    CHECK(ric_rings_block_commit(&block, n));
    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 0);
    CHECK(events.cursor == 160u && events.count == 0u);
}

static void full_block_and_once_only_external(void)
{
    ric_rings_event_scheduler_t events;
    ric_rings_block_scheduler_t block = {0};
    uint32_t n, total = 0u, calls = 0u;
    uint8_t strum, sources;
    ric_rings_event_scheduler_init(&events, 1000u);
    CHECK(ric_rings_block_begin(&block, &events, 141u, 1u));
    while (ric_rings_block_next(&block, &n, &strum, &sources) == 1) {
        CHECK(n > 0u && n <= 24u);
        CHECK(strum == (calls == 0u ? 1u : 0u));
        CHECK(sources == 0u);
        total += n;
        ++calls;
        CHECK(ric_rings_block_commit(&block, n));
    }
    CHECK(total == 141u && calls == 6u);
}

static void due_at_start_and_cancel(void)
{
    ric_rings_event_scheduler_t events;
    ric_rings_block_scheduler_t block = {0};
    uint32_t n;
    uint8_t strum, sources;
    ric_rings_event_scheduler_init(&events, 77u);
    CHECK(ric_rings_event_schedule(&events, 77u, MARBLES_TRIGGER_MASK_T2));
    CHECK(ric_rings_block_begin(&block, &events, 24u, 0u));
    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 24u && strum == 1u && sources == MARBLES_TRIGGER_MASK_T2);
    CHECK(!ric_rings_block_commit(&block, 23u));
    ric_rings_block_cancel_plan(&block);
    CHECK(events.count == 1u && events.cursor == 77u);
    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(strum == 1u && sources == MARBLES_TRIGGER_MASK_T2);
    CHECK(ric_rings_block_commit(&block, n));
    CHECK(events.count == 0u && events.cursor == 101u);
}

static void malformed_queue_and_atomic_commit(void)
{
 ric_rings_event_scheduler_t e; ric_rings_block_scheduler_t b={0}; uint32_t n; uint8_t s,m;
 ric_rings_event_scheduler_init(&e,0u); CHECK(ric_rings_event_schedule(&e,0u,MARBLES_TRIGGER_MASK_T1));
 CHECK(ric_rings_block_begin(&b,&e,24u,0u)); CHECK(ric_rings_block_next(&b,&n,&s,&m)==1);
 e.count=RIC_RINGS_EVENT_QUEUE_CAPACITY+1u; CHECK(!ric_rings_block_commit(&b,n));
 CHECK(e.count==RIC_RINGS_EVENT_QUEUE_CAPACITY+1u && e.cursor==0u);
 ric_rings_event_scheduler_init(&e,0u); ric_rings_block_scheduler_init(&b);
 CHECK(ric_rings_event_schedule(&e,0u,MARBLES_TRIGGER_MASK_T2)); CHECK(ric_rings_block_begin(&b,&e,24u,0u));
 CHECK(ric_rings_block_next(&b,&n,&s,&m)==1); CHECK(ric_rings_block_commit(&b,n));
 CHECK(e.count==0u && e.cursor==24u);
}
static void event_after_block_remains_queued(void)
{
    ric_rings_event_scheduler_t events;
    ric_rings_block_scheduler_t block = {0};
    uint32_t n;
    uint8_t strum, sources;
    ric_rings_event_scheduler_init(&events, 0u);
    CHECK(ric_rings_event_schedule(&events, 50u, MARBLES_TRIGGER_MASK_T1));
    CHECK(ric_rings_block_begin(&block, &events, 24u, 0u));
    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 1);
    CHECK(n == 24u && strum == 0u);
    CHECK(ric_rings_block_commit(&block, n));
    CHECK(ric_rings_block_next(&block, &n, &strum, &sources) == 0);
    CHECK(events.count == 1u && events.events[0].frame == 50u);
}

int main(void)
{
    merge_external_and_marbles();
    full_block_and_once_only_external();
    due_at_start_and_cancel();
    malformed_queue_and_atomic_commit();
    event_after_block_remains_queued();
    if (failures) return 1;
    puts("Rings block planner: Strummer once-per-block result, exact T1/T2 boundaries, 24-frame chunks and transactional event consumption passed");
    return 0;
}
