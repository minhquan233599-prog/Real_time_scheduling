#ifndef XV6_RT_WORKLOAD_H
#define XV6_RT_WORKLOAD_H

#define CAL_SCALE 1000

void run_blocks(int blocks);

int calibrate(int *measured_blocks, int *maximum_time);

int blocks_for_ticks(int target_ticks);

#endif
