#ifndef XV6_RT_WORKLOAD_H
#define XV6_RT_WORKLOAD_H

#define CAL_SCALE 1000

void run_blocks(int blocks);

int calibrate(int *measured_blocks, int *maximum_time);

int blocks_for_ticks(int target_ticks);

// Kept for rt_w4test until the suite is integrated.
static inline void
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
