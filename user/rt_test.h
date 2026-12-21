#ifndef XV6_RT_TEST_H
#define XV6_RT_TEST_H

#include "kernel/types.h"
#include "kernel/rttrace.h"
#include "user/user.h"
#include "user/rt_workload.h"

#include "kernel/schedpolicy.h"

int report(const char *name, int ok);
int countfree(void);
int parse_runs(int argc, char **argv);
void run_periodic(int period, int notify) __attribute__((noreturn));
int spawn_periodic(int period);
int wait_pair(int a, int b, int ready);
int measure_preemption(int dispatch, int blocks);
int benchmark(int dispatch, int blocks);

#endif
