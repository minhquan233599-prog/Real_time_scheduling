#ifndef XV6_RT_WORKLOAD_H
#define XV6_RT_WORKLOAD_H
// Synthetic elapsed-time workload, including time preempted by other jobs.
// Poll uptime at most twice per timer interval to bound trace volume.
static void
run_elapsed(int duration)
{
  uint start = uptime();
  while ((uint)(uptime() - start) < (uint)duration) {
    uint64 begin = r_time();
    while (r_time() - begin < TIMER_INTERVAL / 2) {
    }
  }
}

#endif
