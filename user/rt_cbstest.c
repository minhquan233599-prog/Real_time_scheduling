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
        printf("CBS TRACE: budget exhausted at %lu, refill due %lu\n", e.tick,
               deadline);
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
      if (e.type == RT_EV_DISPATCH && e.aux == RT_TRACE_EDF && e.cpu == 0 &&
          e.job_id == 1 && throttled)
        peer_dispatched = 1;
      if (e.type == RT_EV_COMPLETE) {
        if (!peer_dispatched || !throttled || e.tick > e.deadline)
          return 0;
        completed++;
        printf(
          "CBS TRACE: EDF peer completed at %lu, deadline=%lu, misses=%lu\n",
          e.tick, e.deadline, e.misses);
      }
    }
  }
  return releases == 1 && exhausted >= 2 && refills >= 2 && completed == 1;
}

static int
verify_competition(int count, int server, int peer, int report)
{
  struct {
    uint64 deadline;
    int remaining;
    int throttled;
    int refills;
  } state[2] = {{0}};
  const int periods[] = {PERIOD, PEER_PERIOD};
  const int budgets[] = {BUDGET, PEER_BUDGET};
  int peer_awake = 0, handed_off = 0;
  for (int i = 0; i < count; i++) {
    struct rt_trace_event e;
    if (rt_trace_read(i, &e) != 1)
      return 0;
    if (e.pid != server && e.pid != peer)
      continue;
    int k = e.pid == peer;
    if (e.type == RT_EV_RELEASE || e.type == RT_EV_REFILL) {
      if (e.remaining != budgets[k] || e.deadline != e.tick + periods[k])
        return 0;
      if (e.type == RT_EV_REFILL) {
        if (!state[k].throttled || e.tick != state[k].deadline)
          return 0;
        if (report && !state[k].refills)
          printf("CBS PAIR TRACE: %c refilled at %lu, new deadline=%lu\n",
                 'A' + k, e.tick, e.deadline);
        state[k].refills++;
      }
      state[k].deadline = e.deadline;
      state[k].remaining = e.remaining;
      state[k].throttled = 0;
    } else if (e.type == RT_EV_CBS_WAKE) {
      if (k)
        peer_awake = 1;
      state[k].deadline = e.deadline;
      state[k].remaining = e.remaining;
    } else if (e.type == RT_EV_TICK) {
      if (e.cpu != 0 || state[k].throttled || e.aux != state[k].remaining ||
          e.remaining != --state[k].remaining)
        return 0;
    } else if (e.type == RT_EV_BUDGET0) {
      if (state[k].throttled || state[k].remaining != 0)
        return 0;
      state[k].throttled = 1;
    } else if (e.type == RT_EV_DISPATCH && e.aux == RT_TRACE_EDF) {
      if (e.cpu != 0 || state[k].throttled)
        return 0;
      if (k && peer_awake && state[0].deadline < state[1].deadline) {
        if (!state[0].throttled)
          return 0;
        if (report && !handed_off)
          printf(
            "CBS PAIR TRACE: B dispatched at %lu while A throttled until %lu\n",
            e.tick, state[0].deadline);
        handed_off = 1;
      }
    }
  }
  return handed_off && state[0].refills > 0 && state[1].refills > 0;
}

static int
run_pair(int competing, int export_trace)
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
    int rc = competing ? sched_setcbs(PEER_PERIOD, PEER_BUDGET)
                       : sched_setdeadline(PEER_PERIOD, PEER_BUDGET);
    if (rc != 0 || write(ready[1], "r", 1) != 1 ||
        read(gate[0], &token, 1) != 1)
      exit(1);
    if (competing) {
      for (;;)
        asm volatile("" ::: "memory");
    }
    exit(rt_job_done() != 0);
  }
  close(ready[1]);
  close(gate[0]);
  char token;
  if (peer > 0 && read(ready[0], &token, 1) == 1) {
    if (competing)
      pause(3); // Let B block in read before A opens the gate.
    server = fork();
  }
  if (server == 0) {
    if (sched_setcbs(PERIOD, BUDGET) != 0 || write(gate[1], "g", 1) != 1)
      exit(1);
    for (;;)
      asm volatile("" ::: "memory");
  }
  close(ready[0]);
  close(gate[1]);
  if (server > 0) {
    if (competing) {
      ok = pause(PERIOD + PEER_PERIOD) == 0;
      kill(peer);
    } else {
      ok = child_passed(peer);
      if (ok)
        pause(PERIOD + 1);
    }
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
  if (!ok || count <= 0 || rt_trace_ctl(RT_TRACE_LOST) != 0)
    return 0;
  if (competing)
    return verify_competition(count, server, peer, export_trace);
  return verify_trace(count, server, peer, export_trace);
}

static int
wakeup_case(void)
{
  enum { P = 120, Q = 24, USED = 6 };
  if (rt_trace_ctl(RT_TRACE_START) != 0)
    return 0;
  int server = fork();
  if (server == 0) {
    if (sched_setcbs(P, Q) != 0)
      exit(1);
    uint start = uptime();
    while ((uint)uptime() - start < USED) {
      // Space out uptime calls so their dispatch events fit in the trace.
      for (volatile int i = 0; i < 100000; i++)
        ;
    }
    // A short pause stays within the reservation. A longer pause gets
    // repeated real wakeups from the timer until the reset rule applies.
    exit(pause(2) < 0 || pause(P - Q) < 0);
  }
  int ok = child_passed(server);
  int count = rt_trace_ctl(RT_TRACE_STOP);
  if (!ok || count <= 0 || rt_trace_ctl(RT_TRACE_LOST) != 0)
    return 0;

  uint64 deadline = 0;
  int remaining = 0, kept = 0, reinitialized = 0;
  for (int i = 0; i < count; i++) {
    struct rt_trace_event e;
    if (rt_trace_read(i, &e) != 1)
      return 0;
    if (e.pid != server)
      continue;
    if (e.type == RT_EV_RELEASE || e.type == RT_EV_TICK) {
      deadline = e.deadline;
      remaining = e.remaining;
    } else if (e.type == RT_EV_CBS_WAKE) {
      if (deadline == 0 || remaining <= 0)
        return 0;
      int reset =
        e.tick >= deadline || (uint64)remaining * P > (deadline - e.tick) * Q;
      if (e.aux != reset)
        return 0;
      if (reset) {
        if (!kept || e.deadline != e.tick + P || e.remaining != Q)
          return 0;
        if (!reinitialized)
          printf(
            "CBS WAKE TRACE: reset at %lu, budget %d -> %d, deadline %lu -> %lu\n",
            e.tick, remaining, e.remaining, deadline, e.deadline);
        reinitialized = 1;
      } else {
        if (e.deadline != deadline || e.remaining != remaining)
          return 0;
        if (!kept)
          printf("CBS WAKE TRACE: kept at %lu, budget=%d, deadline=%lu\n",
                 e.tick, remaining, deadline);
        kept = 1;
      }
      deadline = e.deadline;
      remaining = e.remaining;
    } else if (e.type == RT_EV_BUDGET0 || e.type == RT_EV_REFILL) {
      return 0;
    }
  }
  return kept && reinitialized;
}

int
main(void)
{
  // QEMU virt timebase is 10 MHz.
  printf("CBS TICK_US: %d\n", TIMER_INTERVAL / 10);
  int original = sched_getpolicy();
  int ok = registration();
  printf("CBS admission and syscall errors: %s\n", ok ? "PASS" : "FAIL");
  if (ok) {
    ok = wakeup_case();
    printf("CBS sleep/wakeup: %s\n", ok ? "PASS" : "FAIL");
  }
  int passes = 0;
  for (int i = 1; ok && i <= RUNS; i++) {
    int pass = run_pair(0, i == 1);
    printf("CBS RUN %d: %s\n", i, pass ? "PASS" : "FAIL");
    passes += pass;
  }
  int competing_passes = 0;
  for (int i = 1; ok && i <= RUNS; i++)
    competing_passes += run_pair(1, i == 1);
  int competing_ok = competing_passes == RUNS;
  printf("CBS two servers: %d/%d %s\n", competing_passes, RUNS,
         competing_ok ? "PASS" : "FAIL");
  ok &= sched_setpolicy(original) == 0;
  ok &= passes == RUNS && competing_ok;
  printf("CBS RESULT: %d/%d %s\n", passes, RUNS, ok ? "PASS" : "FAIL");
  exit(!ok);
}
