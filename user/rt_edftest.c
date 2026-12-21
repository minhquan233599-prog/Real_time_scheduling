#include "user/rt_test.h"
#include "kernel/param.h"

// For the tie test, register a cohort before the second release. Workers
// immediately complete job 1. Workers registered in the same tick then
// become eligible together inside rt_clock_tick, before any dispatch.
#define ORDER_WORKERS 12

static int
test_edf_order(int tie)
{
  const char *name = tie ? "EDF tie-break by PID" : "EDF earliest deadline";
  int n = tie ? ORDER_WORKERS : 2;
  int gate[2], pids[ORDER_WORKERS];
  if (pipe(gate) < 0)
    return report(name, 0);
  if (rt_trace_ctl(RT_TRACE_START) != 0) {
    close(gate[0]);
    close(gate[1]);
    return report(name, 0);
  }
  int spawned = 0;
  for (; spawned < n; spawned++) {
    int pid = fork();
    if (pid < 0)
      break;
    if (pid == 0) {
      close(gate[1]);
      char token;
      if (read(gate[0], &token, 1) != 1)
        exit(1);
      close(gate[0]);
      // Coprime periods meet every 35 ticks even with different phases.
      int period = tie ? 32 : (spawned == 0 ? 5 : 7);
      if (sched_setdeadline(period, 1) != 0)
        exit(1);
      for (int job = 0; job < (tie ? 1 : 10); job++)
        if (rt_job_done() != 0)
          exit(1);
      exit(0);
    }
    pids[spawned] = pid;
  }
  close(gate[0]);
  char tokens[ORDER_WORKERS] = {0};
  int workers_ok = spawned == n && write(gate[1], tokens, n) == n;
  close(gate[1]);
  for (int i = 0; i < spawned; i++) {
    int status = -1;
    if (wait(&status) < 0 || status != 0)
      workers_ok = 0;
  }

  int count = rt_trace_ctl(RT_TRACE_STOP);
  int lost = rt_trace_ctl(RT_TRACE_LOST);
  int valid = count > 0 && lost == 0;
  struct rt_trace_event ready[ORDER_WORKERS] = {0}, e;
  int comparisons = 0, order_ok = 1;
  for (int i = 0; i < count; i++) {
    if (rt_trace_read(i, &e) != 1 || e.seq != i) {
      valid = 0;
      break;
    }
    int w = 0;
    while (w < spawned && pids[w] != e.pid)
      w++;
    if (w == spawned)
      continue;
    if (e.type == RT_EV_RELEASE && e.job_id > 1 && !e.kernel_resume) {
      valid &= e.cpu == 0 && e.remaining > 0 && e.release == e.tick &&
               e.deadline == e.release + e.period;
      ready[w] = e;
    }
    if (e.type != RT_EV_DISPATCH)
      continue;
    if (ready[w].pid && e.aux == RT_TRACE_EDF) {
      valid &= e.job_id == ready[w].job_id && e.deadline == ready[w].deadline &&
               !e.kernel_resume && e.remaining > 0 && e.cpu == 0;
      for (int j = 0; j < spawned; j++) {
        if (j == w || !ready[j].pid || ready[j].release != ready[w].release ||
            (ready[j].deadline == e.deadline) != tie)
          continue;
        int correct = e.deadline < ready[j].deadline ||
                      (e.deadline == ready[j].deadline && e.pid < pids[j]);
        printf("ORDER tick=%lu pid=%d deadline=%lu peer=%d deadline=%lu [%s]\n",
               e.tick, e.pid, e.deadline, pids[j], ready[j].deadline,
               correct ? "PASS" : "FAIL");
        comparisons++;
        order_ok &= correct;
      }
    }
    // First dispatch consumes this witness. The peer has not run since release.
    ready[w].pid = 0;
  }
  valid &= count >= 0 && rt_trace_read(count, &e) == 0;
  printf("ORDER TRACE: events=%d lost=%d comparisons=%d\n", count, lost,
         comparisons);
  if (!workers_ok || !valid)
    printf("ORDER SETUP: worker or trace failure\n");
  else if (!comparisons)
    printf("ORDER COVERAGE: missing eligible pair\n");
  else if (!order_ok)
    printf("ORDER SCHEDULER: wrong dispatch\n");
  return report(name, workers_ok && valid && comparisons && order_ok);
}

static int
test_fallback(void)
{
  if (rt_trace_ctl(RT_TRACE_START) != 0)
    return report("fallback", 0);

  // Keep normal tasks runnable even when other harts take the first ones.
  int normal[NCPU];
  int workers = 0;
  for (; workers < NCPU; workers++) {
    int pid = fork();
    if (pid < 0)
      break;
    if (pid == 0) {
      uint start = uptime();
      while ((uint)(uptime() - start) < 100)
        run_blocks(1);
      exit(0);
    }
    normal[workers] = pid;
  }
  int child = spawn_periodic(16);
  int worker_ok = child > 0 && workers == NCPU;
  for (int i = 0; i < workers + (child > 0); i++) {
    int status = -1;
    if (wait(&status) < 0 || status != 0)
      worker_ok = 0;
  }
  int count = rt_trace_ctl(RT_TRACE_STOP);
  int lost = rt_trace_ctl(RT_TRACE_LOST);

  int valid = count > 0 && lost == 0;
  int waiting = 0;
  int observed = 0;
  uint64 next_release = 0;
  struct rt_trace_event e;

  for (int i = 0; i < count; i++) {
    if (rt_trace_read(i, &e) != 1) {
      valid = 0;
      break;
    }

    if (e.seq != i)
      valid = 0;

    if (e.pid == child && e.type == RT_EV_COMPLETE) {
      waiting = 1;
      next_release = e.next_release;
    }

    if (e.pid == child && e.type == RT_EV_RELEASE)
      waiting = 0;

    if (e.type == RT_EV_NORMAL && e.cpu == 0 && waiting &&
        e.tick < next_release) {
      for (int j = 0; j < workers; j++)
        if (e.pid == normal[j])
          observed++;
    }
  }

  printf("FALLBACK: observations=%d lost=%d\n", observed, lost);
  return report("fallback", worker_ok && valid && observed > 0);
}

int
main(int argc, char *argv[])
{
  int bench = argc == 2 && strcmp(argv[1], "--bench") == 0;
  int runs = bench ? 1 : parse_runs(argc, argv);
  if (!runs) {
    fprintf(2, "usage: rt_edftest [1..100|--bench]\n");
    exit(1);
  }
  int original = sched_getpolicy();
  if (original < 0 || sched_setpolicy(SCHED_EDF) != 0) {
    printf("EDF RESULT: FAIL (policy)\n");
    exit(1);
  }
  int preempt_blocks = blocks_for_ticks(26);

  if (preempt_blocks <= 0) {
    sched_setpolicy(original);
    printf("EDF RESULT: FAIL (calibration)\n");
    exit(1);
  }

  printf("EDF PREEMPTION: blocks=%d\n", preempt_blocks);

  if (bench) {
    int ok = benchmark(RT_TRACE_EDF, preempt_blocks);
    int restored = report("restore policy", sched_setpolicy(original) == 0);
    if (ok)
      printf("BENCH RESULT: %s\n", restored ? "PASS" : "FAIL");
    exit(ok && restored ? 0 : 1);
  }

  int passed = 0;

  for (int i = 0; i < runs; i++) {
    printf("\nEDF RUN %d/%d\n", i + 1, runs);

    // Chạy riêng hai ca để cả hai đều được thực hiện.
    int deadline_ok = test_edf_order(0);
    int tie_ok = test_edf_order(1);
    int fallback_ok = test_fallback();
    int preempt_ok = measure_preemption(RT_TRACE_EDF, preempt_blocks) >= 0;

    int ok = deadline_ok && tie_ok && fallback_ok && preempt_ok;

    if (ok)
      passed++;

    printf("EDF RUN %d: %s\n", i + 1, ok ? "PASS" : "FAIL");
  }

  int restored = report("restore policy", sched_setpolicy(original) == 0);
  int all_ok = passed == runs && restored;

  printf("\nEDF RESULT: %d/%d %s\n", passed, runs, all_ok ? "PASS" : "FAIL");

  exit(all_ok ? 0 : 1);
}
