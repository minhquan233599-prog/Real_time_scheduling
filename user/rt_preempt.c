#include "user/rt_test.h"

// Thu hồi cả hai worker kể cả khi fork hoặc đồng bộ thất bại.
int
wait_pair(int a, int b, int ready)
{
  int ok = ready && a > 0 && b > 0;
  if (!ok) {
    if (a > 0)
      kill(a);
    if (b > 0)
      kill(b);
  }
  int children = (a > 0) + (b > 0);
  for (int i = 0; i < children; i++) {
    int status = -1;
    int pid = wait(&status);
    if (pid > 0 && pid == a)
      a = -1;
    else if (pid > 0 && pid == b)
      b = -1;
    else
      ok = 0;
    if (status != 0)
      ok = 0;
  }
  return ok;
}

// Trả độ trễ lớn nhất, hoặc -1 nếu mẫu lỗi hay thiếu tình huống.
int
measure_preemption(int policy, int blocks)
{
  int edf = policy == RT_TRACE_EDF;
  if (rt_trace_ctl(RT_TRACE_START) != 0) {
    if (edf)
      report("preemption", 0);
    return -1;
  }
  // A low-priority worker that registers first can finish before high starts.
  int ready[2];
  if (pipe(ready) < 0) {
    rt_trace_ctl(RT_TRACE_STOP);
    return -1;
  }
  int high = fork();
  if (high == 0) {
    close(ready[0]);
    run_periodic(8, ready[1]);
  }
  close(ready[1]);
  int low = fork();
  if (low == 0) {
    char token;
    if (read(ready[0], &token, 1) != 1)
      exit(1);
    close(ready[0]);
    if (sched_setdeadline(80, 40) != 0)
      exit(1);
    run_blocks(blocks);
    exit(0);
  }
  close(ready[0]);
  int ok = wait_pair(high, low, 1);
  int count = rt_trace_ctl(RT_TRACE_STOP);
  int lost = rt_trace_ctl(RT_TRACE_LOST);
  uint64 previous = 0, low_tick = ~0ULL, low_deadline = 0, release_tick = 0;
  int pending = 0, observed = 0, maximum = -1;

  for (int i = 0; i < count; i++) {
    struct rt_trace_event e;
    if (rt_trace_read(i, &e) != 1) {
      ok = 0;
      break;
    }
    if (e.seq != i || e.tick < previous)
      ok = 0;
    previous = e.tick;
    if ((e.pid == high || e.pid == low) &&
        (e.type == RT_EV_MISS || (e.type != RT_EV_NORMAL && e.cpu != 0)))
      ok = 0;

    // High được release khi low đang chạy và còn budget.
    if (e.pid == low && e.type == RT_EV_TICK) {
      low_tick = e.remaining > 0 ? e.tick : ~0ULL;
      low_deadline = e.deadline;
    }
    if (e.pid == high && e.type == RT_EV_RELEASE && e.job_id > 1 &&
        !e.kernel_resume && low_tick == e.tick && e.remaining > 0 &&
        (!edf || e.deadline < low_deadline)) {
      if (pending)
        ok = 0;
      pending = 1;
      release_tick = e.tick;
    }
    if (!pending || e.cpu != 0)
      continue;
    if (e.type == RT_EV_NORMAL) {
      ok = 0;
      pending = 0;
      observed++;
      continue;
    }
    if (e.type != RT_EV_DISPATCH || e.aux == RT_TRACE_KERNEL)
      continue;

    int correct =
      e.pid == high && e.aux == policy && !e.kernel_resume && e.remaining > 0;
    int delay = (int)(e.tick - release_tick);
    if (!correct)
      ok = 0;
    else if (delay > maximum)
      maximum = delay;
    observed++;
    pending = 0;
    if (edf)
      printf("PREEMPT: expected=%d actual=%d delay_ticks=%d [%s]\n", high,
             e.pid, delay, correct ? "PASS" : "FAIL");
  }

  ok = ok && lost == 0 && !pending && observed > 0;
  if (edf) {
    printf("PREEMPT TRACE: observations=%d lost=%d\n", observed, lost);
    if (!observed)
      printf("PREEMPT: missing required scenario\n");
    report("preemption", ok);
  } else {
    printf("RM BENCH TRACE: events=%d lost=%d observations=%d [%s]\n", count,
           lost, observed, ok ? "PASS" : "FAIL");
  }
  return ok ? maximum : -1;
}

int
benchmark(int policy, int blocks)
{
  int edf = policy == RT_TRACE_EDF;
  const char *prefix = edf ? "" : "RM ";
  int sum = 0, minimum = 0, maximum = 0;
  printf("%sBENCH: preemption %s, unit=tick, repetitions=5\n", prefix,
         edf ? "response" : "delay");
  for (int i = 0; i < 5; i++) {
    int delay = measure_preemption(policy, blocks);
    if (delay < 0) {
      if (edf)
        printf("BENCH RESULT: FAIL (invalid run %d)\n", i + 1);
      else
        printf("RM BENCH SAMPLE %d: FAIL (invalid measurement)\n", i + 1);
      return 0;
    }
    sum += delay;
    if (i == 0 || delay < minimum)
      minimum = delay;
    if (delay > maximum)
      maximum = delay;
    printf("%sBENCH SAMPLE %d: max_delay=%d ticks\n", prefix, i + 1, delay);
  }
  int mean100 = sum * 100 / 5;
  printf(
    "%sBENCH SUMMARY: n=5 mean=%d.%d%d ticks min=%d max=%d range=%d ticks\n",
    prefix, mean100 / 100, mean100 / 10 % 10, mean100 % 10, minimum, maximum,
    maximum - minimum);
  return 1;
}
