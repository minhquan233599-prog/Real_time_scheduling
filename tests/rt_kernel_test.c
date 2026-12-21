// Compile the production rt.c on the host with process/lock/trace stubs.
// Tests state transitions only. QEMU tests exercise real interrupts and locks.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/spinlock.h"
typedef uint64 *pagetable_t;
#include "kernel/proc.h"
#include "kernel/rttrace.h"

struct proc proc[NPROC];
struct spinlock rt_lock;
uint64 rt_now;
static struct proc *current;
static int cpu;
static struct rt_trace_event events[128];
static int count;

static void
acquire(struct spinlock *lock)
{
  assert(!lock->locked);
  lock->locked = 1;
}
static void
release(struct spinlock *lock)
{
  assert(lock->locked);
  lock->locked = 0;
}
static int
cpuid(void)
{
  return cpu;
}
static struct proc *
myproc(void)
{
  return current;
}
static void
sched(void)
{
  abort();
}
static void
kexit(int status)
{
  (void)status;
  abort();
}
static void
panic(char *message)
{
  (void)message;
  abort();
}
static void
rt_trace_emit_locked(struct proc *p, int type, int aux)
{
  assert(rt_lock.locked && count < 128);
  events[count++] = (struct rt_trace_event){.type = type,
                                            .tick = rt_now,
                                            .job_id = p->rt.job_id,
                                            .release = p->rt.release,
                                            .deadline = p->rt.deadline,
                                            .next_release = p->rt.next_release,
                                            .remaining = p->rt.remaining,
                                            .misses = p->rt.deadline_misses,
                                            .aux = aux};
}
#define RT_HOST_TEST
#include "kernel/rt.c"

static void
setup(void)
{
  memset(proc, 0, sizeof(proc));
  memset(&rt_lock, 0, sizeof(rt_lock));
  count = 0;
  rt_now = 100;
  cpu = 0;
  current = &proc[0];
  acquire(&rt_lock);
  rt_start_locked(current, 6, 2);
  release(&rt_lock);
  assert(current->rt.deadline == 106 && current->rt.job_id == 1);
}

static void
advance(uint64 target, int running)
{
  current = running ? &proc[0] : 0;
  while (rt_now < target)
    rt_clock_tick();
  current = &proc[0];
}

int
main(void)
{
  setup();
  advance(105, 0);
  assert(rt_finish_current_job() == 0);
  assert(proc[0].rt.deadline_misses == 0);
  assert(rt_finish_current_job() == -1);
  advance(106, 0);
  assert(proc[0].rt.job_id == 2 && proc[0].rt.release == 106);
  puts("RT STATE: completion before D and next release PASS");

  setup();
  advance(106, 0);
  assert(events[count - 1].type == RT_EV_REFILL);
  assert(rt_finish_current_job() == 0);
  assert(events[count - 2].type == RT_EV_COMPLETE);
  assert(events[count - 2].tick == 106 &&
         events[count - 2].next_release == 106);
  assert(events[count - 1].type == RT_EV_RELEASE);
  assert(proc[0].rt.release == 106 && proc[0].rt.job_id == 2);
  assert(proc[0].rt.deadline_misses == 0);
  puts("[PASS] T16 | Complete at the deadline and release the next job");

  setup();
  advance(102, 1);
  assert(proc[0].rt.remaining == 0 && proc[0].rt.job_state == RT_JOB_THROTTLED);
  assert(events[count - 1].type == RT_EV_BUDGET0);
  advance(106, 0);
  assert(proc[0].rt.remaining == 2 && proc[0].rt.deadline_misses == 0);
  advance(107, 0);
  assert(events[count - 1].type == RT_EV_MISS && events[count - 1].tick == 107);
  advance(119, 0);
  assert(proc[0].rt.deadline_misses == 1 && proc[0].rt.job_id == 1);
  assert(proc[0].rt.release == 100 && proc[0].rt.deadline == 106);
  assert(rt_finish_current_job() == 0);
  advance(124, 0);
  assert(proc[0].rt.job_id == 2 && proc[0].rt.release == 124);
  advance(131, 0);
  assert(proc[0].rt.deadline_misses == 2);
  puts("RT STATE: budget, refill, D+1 miss and cumulative counter PASS");

  setup();
  cpu = 1;
  rt_clock_tick();
  assert(rt_now == 100 && proc[0].rt.remaining == 2);
  puts("RT STATE: only CPU 0 advances RT clock PASS");
  proc[0].rt.active = 0;
  assert(rt_finish_current_job() == -1);

  setup();
  proc[0].rt.cbs = 1;
  assert(rt_finish_current_job() == -1);
  advance(101, 1);
  advance(102, 0);
  rt_cbs_wakeup(&proc[0]);
  assert(events[count - 1].type == RT_EV_CBS_WAKE && events[count - 1].aux == 0);
  assert(proc[0].rt.remaining == 1 && proc[0].rt.deadline == 106);
  advance(104, 0);
  rt_cbs_wakeup(&proc[0]);
  assert(events[count - 1].type == RT_EV_CBS_WAKE && events[count - 1].aux == 1);
  assert(proc[0].rt.remaining == 2 && proc[0].rt.deadline == 110);
  advance(106, 1);
  rt_cbs_wakeup(&proc[0]);
  advance(109, 0);
  assert(events[count - 1].type == RT_EV_BUDGET0);
  assert(proc[0].rt.job_state == RT_JOB_THROTTLED);
  advance(110, 0);
  assert(events[count - 1].type == RT_EV_REFILL && events[count - 1].tick == 110);
  assert(proc[0].rt.remaining == 2 && proc[0].rt.deadline == 116);
  assert(proc[0].rt.deadline_misses == 0);
  puts("CBS STATE: wakeup, throttling and deadline replenishment PASS");
  puts("RT STATE SUITE: PASS");
  return 0;
}
