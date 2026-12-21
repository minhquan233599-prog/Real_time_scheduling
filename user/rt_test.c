#include "user/rt_test.h"
#include "kernel/riscv.h"

int
report(const char *name, int ok)
{
  printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
  return ok;
}

// sbrk cấp trang ngay. Trả lại đúng số trang vừa cấp trước khi đo tiếp.
int
countfree(void)
{
  int pages = 0;
  while (sbrk(PGSIZE) != SBRK_ERROR)
    pages++;
  if (pages > 0 && sbrk(-pages * PGSIZE) == SBRK_ERROR)
    return -1;
  return pages;
}

int
parse_runs(int argc, char **argv)
{
  if (argc == 1)
    return 1;
  int runs = 0;
  if (argc == 2) {
    for (const char *p = argv[1]; *p; p++) {
      if (*p < '0' || *p > '9')
        return 0;
      runs = runs * 10 + (*p - '0');
      if (runs > 100)
        return 0;
    }
  }
  return runs;
}

// Signal readiness only after the first RT job has been released.
void
run_periodic(int period, int notify)
{
  if (sched_setdeadline(period, 2) != 0)
    exit(1);
  if (notify >= 0) {
    if (write(notify, "R", 1) != 1)
      exit(1);
    close(notify);
  }
  for (int job = 0; job < 3; job++) {
    for (volatile int n = 0; n < 20000; n++) {
    }
    if (rt_job_done() != 0)
      exit(1);
  }
  exit(0);
}

int
spawn_periodic(int period)
{
  int pid = fork();
  if (pid == 0)
    run_periodic(period, -1);
  return pid;
}
