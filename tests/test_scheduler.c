/*
 * test_scheduler.c — Tests for the task table (scheduler.c)
 */
#include "test_util.h"
#include "../include/scheduler.h"

static const char *run(void (*fn)(void))
{
    capture_start();
    fn();
    return capture_end();
}

static const char *kill_task(int id)
{
    capture_start();
    sched_kill(id);
    return capture_end();
}

int main(void)
{
    printf("╔═══════════════════════════════════════════╗\n");
    printf("║   Task Scheduler — Test Suite             ║\n");
    printf("╚═══════════════════════════════════════════╝\n");

    printf("\n--- start / list ---\n");
    sched_init();
    ASSERT(contains(run(sched_list), "No active tasks"), "empty table lists 'No active tasks'");

    ASSERT(contains(run(sched_start_task), "Started task ID: 1"), "first task gets ID 1");
    ASSERT(contains(run(sched_start_task), "Started task ID: 2"), "second task gets ID 2");
    run(sched_start_task);
    run(sched_start_task);

    const char *out = run(sched_list);
    ASSERT(count_of(out, "Task ID:") == MAX_TASKS, "list shows all 4 tasks");
    ASSERT(contains(out, "Task ID: 1 |") && contains(out, "Task ID: 4 |"), "list shows IDs 1 and 4");

    ASSERT(contains(run(sched_start_task), "No free task slots"), "a 5th task is rejected (MAX_TASKS = 4)");

    printf("\n--- kill ---\n");
    ASSERT(contains(kill_task(2), "Task killed"), "kill 2 removes task 2");
    out = run(sched_list);
    ASSERT(count_of(out, "Task ID:") == 3 && !contains(out, "Task ID: 2 "), "task 2 is no longer listed");
    ASSERT(contains(kill_task(2), "Task not found"), "killing task 2 again fails");
    ASSERT(contains(kill_task(99), "Task not found"), "killing an unknown ID fails");

    ASSERT(contains(run(sched_start_task), "Started task ID: 5"), "freed slot is reused; IDs keep counting up");

    printf("\n--- elapsed time ---\n");
    sleep(1);
    sched_update();
    out = run(sched_list);
    ASSERT(!contains(out, "elapsed time (s): 0"), "after sleeping 1 s and sched_update(), elapsed is >= 1");

    kill_task(1); kill_task(3); kill_task(4); kill_task(5);
    ASSERT(contains(run(sched_list), "No active tasks"), "killing every task empties the table");

    return print_results();
}
