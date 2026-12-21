#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/rttrace.h"
#include "kernel/schedpolicy.h"
#include "user/user.h"

// Leave setup and dispatch headroom at 1 ms while keeping EDF utilization low.
enum { RUNS = 10, PERIOD = 40, BUDGET = 8, PEER_PERIOD = 80, PEER_BUDGET = 12 };

static int
child_passed(int pid)
{
  int status = -1;
  return pid > 0 && wait(&status) == pid && status == 0;
}

static int
registration(void)
{
  if (sched_setcbs(0, 1) != -1 || sched_setcbs(4, -1) != -1 ||
      sched_setcbs(4, 5) != -1 || sched_setpolicy(SCHED_RM) != 0)
    return 0;
  int rejected = sched_setcbs(4, 1) == -4;
  if (sched_setpolicy(SCHED_EDF) != 0 || !rejected)
    return 0;

  int holder = fork();
  if (holder == 0) {
    if (sched_setcbs(4, 2) != 0 || sched_setcbs(4, 2) != 0 ||
        sched_setcbs(4, 1) != -3 || sched_setdeadline(4, 2) != -3 ||
        rt_job_done() != -1)
      exit(1);
    int child = fork();
    if (child == 0)
      exit(sched_setcbs(4, 3) != -2 || sched_setdeadline(4, 2) != 0);
    if (!child_passed(child))
      exit(1);
    child = fork();
    if (child == 0)
      exit(sched_setdeadline(4, 3) != -2 || sched_setcbs(4, 2) != 0);
    exit(!child_passed(child));
  }
  return child_passed(holder);
}

static int
verify_trace(int count, int server, int peer, int export_trace)
{
  int releases = 0, exhausted = 0, refills = 0, completed = 0;
  int peer_dispatched = 0;
  int remaining = 0, throttled = 0;
  uint64 deadline = 0;
  for (int i = 0; i < count; i++) {
    struct rt_trace_event e;
    if (rt_trace_read(i, &e) != 1)
      return 0;
    if (export_trace && (e.pid == server || e.pid == peer) &&
        ((e.type == RT_EV_DISPATCH && e.aux == RT_TRACE_EDF) ||
         e.type == RT_EV_RELEASE || e.type == RT_EV_TICK ||
         e.type == RT_EV_BUDGET0 || e.type == RT_EV_COMPLETE ||
         e.type == RT_EV_REFILL)) {
      printf("CBS CSV,%d,%c,%d,%lu,%lu,%d\n", e.seq,
             e.pid == server ? 'A' : 'B', e.type, e.tick, e.deadline,
             e.remaining);
    }
    if (e.pid == server) {
      switch (e.type) {
      case RT_EV_RELEASE:
        releases++;
        remaining = e.remaining;
        deadline = e.deadline;
        if (remaining != BUDGET || deadline != e.tick + PERIOD)
          return 0;
        break;
      case RT_EV_TICK:
        if (e.cpu != 0 || throttled || e.aux != remaining ||
            e.remaining != --remaining || remaining < 0)
          return 0;
        break;
      case RT_EV_BUDGET0:
        if (remaining != 0 || throttled || e.tick >= deadline)
          return 0;
        throttled = 1;
        exhausted++;
        printf("CBS TRACE: budget exhausted at %lu, refill due %lu\n",
               e.tick, deadline);
        break;
      case RT_EV_DISPATCH:
        if (e.aux == RT_TRACE_EDF && (throttled || e.remaining != remaining))
          return 0;
        break;
      case RT_EV_REFILL:
        if (!throttled || e.tick != deadline || e.remaining != BUDGET ||
            e.deadline != deadline + PERIOD)
          return 0;
        throttled = 0;
        refills++;
        remaining = e.remaining;
        deadline = e.deadline;
        printf("CBS TRACE: refill at %lu, remaining=%d, new deadline=%lu\n",
               e.tick, remaining, deadline);
        break;
      case RT_EV_MISS:
        return 0;
      }
    }
    if (e.pid == peer) {
      if (e.type == RT_EV_MISS || e.misses != 0)
        return 0;
      if (e.type == RT_EV_DISPATCH && e.aux == RT_TRACE_EDF &&
          e.cpu == 0 && e.job_id == 1 && throttled)
        peer_dispatched = 1;
      if (e.type == RT_EV_COMPLETE) {
        if (!peer_dispatched || !throttled || e.tick > e.deadline)
          return 0;
        completed++;
        printf("CBS TRACE: EDF peer completed at %lu, deadline=%lu, misses=%lu\n",
               e.tick, e.deadline, e.misses);
      }
    }
  }
  return releases == 1 && exhausted >= 2 && refills >= 2 && completed == 1;
}

static int
isolation(int export_trace)
{
  int ready[2], gate[2];
  if (pipe(ready) < 0)
    return 0;
  if (pipe(gate) < 0) {
    close(ready[0]);
    close(ready[1]);
    return 0;
  }
  int peer = -1, server = -1, ok = 0;
  int tracing = rt_trace_ctl(RT_TRACE_START) == 0;
  if (tracing)
    peer = fork();
  if (peer == 0) {
    char token;
    close(ready[0]);
    close(gate[1]);
    if (sched_setdeadline(PEER_PERIOD, PEER_BUDGET) != 0 ||
        write(ready[1], "r", 1) != 1 ||
        read(gate[0], &token, 1) != 1)
      exit(1);
    exit(rt_job_done() != 0);
  }
  close(ready[1]);
  close(gate[0]);
  char token;
  if (peer > 0 && read(ready[0], &token, 1) == 1)
    server = fork();
  if (server == 0) {
    if (sched_setcbs(PERIOD, BUDGET) != 0 || write(gate[1], "g", 1) != 1)
      exit(1);
    for (;;)
      asm volatile("" ::: "memory");
  }
  close(ready[0]);
  close(gate[1]);
  if (server > 0) {
    ok = child_passed(peer);
    if (ok)
      pause(PERIOD + 1);
    kill(server);
    // The server exits after kill. Reap any peer still present on failure.
    while (wait(0) > 0)
      ;
  } else if (peer > 0) {
    wait(0);
  }
  if (!tracing)
    return 0;
  int count = rt_trace_ctl(RT_TRACE_STOP);
  return ok && count > 0 && rt_trace_ctl(RT_TRACE_LOST) == 0 &&
         verify_trace(count, server, peer, export_trace);
}

int
main(void)
{
  // QEMU virt timebase is 10 MHz.
  printf("CBS TICK_US: %d\n", TIMER_INTERVAL / 10);
  int original = sched_getpolicy();
  int ok = registration();
  printf("CBS admission and syscall errors: %s\n", ok ? "PASS" : "FAIL");
  int passes = 0;
  for (int i = 1; ok && i <= RUNS; i++) {
    int pass = isolation(i == 1);
    printf("CBS RUN %d: %s\n", i, pass ? "PASS" : "FAIL");
    passes += pass;
  }
  ok &= sched_setpolicy(original) == 0;
  ok &= passes == RUNS;
  printf("CBS RESULT: %d/%d %s\n", passes, RUNS, ok ? "PASS" : "FAIL");
  exit(!ok);
}
