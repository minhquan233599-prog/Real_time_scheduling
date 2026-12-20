#include "user/rt_test.h"

static int short_blocks;
static int long_blocks;
// Chỉ kiểm tra job đầu; job kế tiếp do rt_job_done tạo ra không thuộc ca test.
struct seen {
  int released, done, remaining, period, ticks;
};

static void
worker(int period, int budget, int blocks, int notify, int gate)
{
  // Worker chạy sớm chỉ đăng ký sau khi worker chạy muộn đã vào pause.
  if (gate >= 0) {
    char token;
    int received = read(gate, &token, 1);
    close(gate);
    if (received != 1)
      exit(1);
  }
  int ok = sched_setdeadline(period, budget) == 0;
  if (notify >= 0) {
    char token = ok ? 'R' : 'F';
    if (write(notify, &token, 1) != 1)
      ok = 0;
    close(notify);
  }
  if (!ok)
    exit(1);

  // Worker đăng ký trước tạm ngủ để worker còn lại bắt đầu tính toán.
  // Sau khi thức, worker này không chờ I/O nữa trước job_done.
  if (notify >= 0)
    pause(4);

  // Đoạn workload chỉ tính toán và đọc đồng hồ.
  // duration là thời gian quan sát, không phải lượng CPU chính xác.
  run_blocks(blocks);

  if (rt_job_done() != 0)
    exit(2);
  exit(0);
}

static int
check_trace(int count, int lost, int a, int b, int tie)
{
  struct seen s[2] = {{0}, {0}};
  int ok = count > 0 && lost == 0;
  int observations = 0;
  int covered = 0;
  uint64 previous = 0;
  int late = tie ? 0 : 1;
  int early = 1 - late;

  for (int i = 0; i < count; i++) {
    struct rt_trace_event e;
    if (rt_trace_read(i, &e) != 1) {
      ok = 0;
      break;
    }
    if (e.seq != i || (i > 0 && e.tick < previous))
      ok = 0;
    previous = e.tick;
    if (e.type == RT_EV_NORMAL)
      continue;
    int k = e.pid == a ? 0 : (e.pid == b ? 1 : -1);
    if (k < 0) {
      ok = 0;
      continue;
    }
    if (e.cpu != 0)
      ok = 0;
    if (e.type == RT_EV_MISS)
      ok = 0;
    if (e.job_id != 1)
      continue;

    if (e.type == RT_EV_RELEASE) {
      s[k].released = 1;
      s[k].period = e.period;
    }
    s[k].remaining = e.remaining;
    if (e.type == RT_EV_TICK)
      s[k].ticks++;
    if (e.type == RT_EV_COMPLETE)
      s[k].done = 1;
    // Bỏ qua đường tiếp tục kernel: worker có thể vẫn đang ở trong pause().
    if (e.type != RT_EV_DISPATCH || e.aux == RT_TRACE_KERNEL)
      continue;

    // Chỉ bắt đầu kiểm tra khi worker muộn thực sự được chọn về workload RM.
    // Khi đó pause() đã kết thúc; worker này không chờ I/O nữa trước job_done().
    if (k == late && e.aux == RT_TRACE_RM && e.kernel_resume == 0 &&
        e.remaining > 0 && s[early].ticks > 0 && !s[early].done)
      covered = 1;
    if (e.aux != RT_TRACE_RM || e.remaining <= 0 || e.kernel_resume)
      ok = 0;

    // Hai worker không có chỗ chờ I/O trong đoạn đang được kiểm tra.
    if (covered && s[0].released && s[1].released && !s[0].done && !s[1].done &&
        s[0].remaining > 0 && s[1].remaining > 0) {
      int expected = tie ? (a < b ? a : b) : b;
      if (observations == 0 || e.pid != expected)
        printf("RM ORDER: tick=%lu expected=%d actual=%d [%s]\n", e.tick,
               expected, e.pid, e.pid == expected ? "PASS" : "FAIL");
      observations++;
      if (e.pid != expected)
        ok = 0;
    }
  }
  if (!covered || observations == 0 || !s[0].done || !s[1].done ||
      s[0].period != 80 || s[1].period != (tie ? 80 : 40))
    ok = 0;
  printf("RM TRACE: events=%d lost=%d observations=%d\n", count, lost,
         observations);
  printf("CHECK RM %s: %s\n", tie ? "tie-break PID" : "shorter period",
         ok ? "PASS" : "FAIL");
  return ok;
}

static int
run_case(int tie)
{
  int ready[2], gate[2];
  if (pipe(ready) < 0)
    return 0;
  if (pipe(gate) < 0) {
    close(ready[0]);
    close(ready[1]);
    return 0;
  }
  if (rt_trace_ctl(RT_TRACE_START) != 0) {
    close(ready[0]);
    close(ready[1]);
    close(gate[0]);
    close(gate[1]);
    return 0;
  }
  int pids[2] = {-1, -1};
  int ok = 1;
  for (int k = 0; k < 2; k++) {
    int pid = fork();
    if (pid < 0) {
      ok = 0;
      break;
    }
    if (pid == 0) {
      int late = k == (tie ? 0 : 1);
      close(ready[0]);
      close(gate[1]);
      if (late)
        close(gate[0]);
      else
        close(ready[1]);
      worker(k == 0 ? 80 : (tie ? 80 : 40), k == 0 ? 30 : 20,
             late ? short_blocks : long_blocks, late ? ready[1] : -1,
             late ? -1 : gate[0]);
      exit(1);
    }
    pids[k] = pid;
  }
  close(ready[1]);
  close(gate[0]);
  char token = 0;
  if (ok && (read(ready[0], &token, 1) != 1 || token != 'R'))
    ok = 0;
  close(ready[0]);
  if (ok && write(gate[1], "G", 1) != 1)
    ok = 0;
  close(gate[1]);
  int a = pids[0], b = pids[1];
  ok = wait_pair(a, b, ok);
  int count = rt_trace_ctl(RT_TRACE_STOP);
  int lost = rt_trace_ctl(RT_TRACE_LOST);
  int trace_ok = check_trace(count, lost, a, b, tie);
  report("RM workers", ok);
  return ok && trace_ok;
}

int
main(int argc, char **argv)
{
  int bench = argc == 2 && strcmp(argv[1], "--bench") == 0;

  // Chế độ đo riêng để bao quanh toàn bộ phiên kiểm thử, không đổi policy.
  if (argc == 2 && strcmp(argv[1], "pages") == 0) {
    int pages = countfree();
    printf("PAGE SNAPSHOT: free=%d [%s]\n", pages, pages > 0 ? "PASS" : "FAIL");
    exit(pages > 0 ? 0 : 1);
  }
  int runs = bench ? 1 : parse_runs(argc, argv);
  if (!runs) {
    fprintf(2, "usage: rt_rmtest [1..100|pages|--bench]\n");
    exit(1);
  }
  int original = sched_getpolicy();
  if ((original != SCHED_EDF && original != SCHED_RM) ||
      sched_setpolicy(SCHED_RM) != 0) {
    printf("RM %sRESULT: FAIL (policy)\n", bench ? "BENCH " : "");
    exit(1);
  }
  if (bench) {
    int blocks = blocks_for_ticks(26);
    if (blocks <= 0) {
      sched_setpolicy(original);
      printf("RM BENCH RESULT: FAIL (calibration)\n");
      exit(1);
    }
    printf("RM BENCH WORKLOAD: blocks=%d\n", blocks);
    int ok = benchmark(RT_TRACE_RM, blocks);
    int restored = report("restore policy", sched_setpolicy(original) == 0);
    printf("RM BENCH RESULT: %s\n", ok && restored ? "PASS" : "FAIL");
    exit(ok && restored ? 0 : 1);
  }

  int before = countfree();
  if (before <= 0) {
    sched_setpolicy(original);
    printf("RM RESULT: FAIL (free-page measurement)\n");
    exit(1);
  }
  short_blocks = blocks_for_ticks(3);

  if (short_blocks <= 0 || short_blocks > 25000000) {
    sched_setpolicy(original);
    printf("RM RESULT: FAIL (calibration)\n");
    exit(1);
  }

  long_blocks = short_blocks * 4;

  printf("RM WORKLOAD: short=%d long=%d blocks\n", short_blocks, long_blocks);

  int passed = 0;
  for (int i = 0; i < runs; i++) {
    printf("\nRM RUN %d/%d\n", i + 1, runs);
    int order = run_case(0);
    int tie = run_case(1);
    int ok = order && tie;
    passed += ok;
    printf("RM RUN %d: %s\n", i + 1, ok ? "PASS" : "FAIL");
  }
  int restored = report("restore policy", sched_setpolicy(original) == 0);
  int after = countfree();
  int pages_ok = after >= before;
  printf("FREE PAGES: before=%d after=%d [%s]\n", before, after,
         pages_ok ? "PASS" : "FAIL");
  int all_ok = passed == runs && restored && pages_ok;
  printf("RM RESULT: %d/%d %s\n", passed, runs, all_ok ? "PASS" : "FAIL");
  exit(all_ok ? 0 : 1);
}
