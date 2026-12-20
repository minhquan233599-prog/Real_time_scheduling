#include "user/rt_test.h"
#include "kernel/param.h"

// Finish both forks before allowing registration in the same 1 ms tick.
static int
spawn_waiting(int period, int gate[2])
{
  int pid = fork();
  if (pid == 0) {
    close(gate[1]);
    char token;
    if (read(gate[0], &token, 1) != 1)
      exit(1);
    close(gate[0]);
    run_periodic(period, -1);
  }
  return pid;
}

// Kiểm tra lần chọn đầu tiên sau khi hai job cùng release.
// equal_deadline = 0: kiểm tra deadline khác nhau.
// equal_deadline = 1: kiểm tra tie-break bằng PID.
static int
test_edf_order_once(int period_a, int period_b, int equal_deadline)
{
  const char *name =
    equal_deadline ? "EDF tie-break by PID" : "EDF earliest deadline";

  if (rt_trace_ctl(RT_TRACE_START) != 0) {
    printf("CHECK %s: FAIL (cannot start trace)\n", name);
    return 0;
  }

  int gate[2];
  if (pipe(gate) < 0) {
    rt_trace_ctl(RT_TRACE_STOP);
    return report(name, 0);
  }
  int pid_a = spawn_waiting(period_a, gate);
  int pid_b = spawn_waiting(period_b, gate);
  close(gate[0]);
  int ready = pid_a > 0 && pid_b > 0 && pause(2) == 0 &&
              write(gate[1], "AB", 2) == 2;
  close(gate[1]);
  int workers_ok = wait_pair(pid_a, pid_b, ready);
  int count = rt_trace_ctl(RT_TRACE_STOP);
  int lost = rt_trace_ctl(RT_TRACE_LOST);

  int trace_ok = count > 0 && lost == 0;
  int order_ok = 1;
  int comparisons = 0;

  // Theo dõi hai release xảy ra trong cùng tick.
  uint64 group_tick = 0;
  struct rt_trace_event a = {0}, b = {0}, e;
  for (int i = 0; i < count; i++) {
    if (rt_trace_read(i, &e) != 1) {
      trace_ok = 0;
      break;
    }
    if (e.seq != i)
      trace_ok = 0;
    if (e.tick != group_tick) {
      group_tick = e.tick;
      a.pid = b.pid = 0;
    }

    // Bỏ job đăng ký đầu vì syscall còn đang chạy trong kernel.
    if (e.type == RT_EV_RELEASE && e.job_id > 1 && !e.kernel_resume) {
      if (e.cpu != 0 || e.remaining <= 0 || e.release != e.tick ||
          e.deadline != e.release + (uint64)e.period) {
        trace_ok = 0;
        continue;
      }
      if (e.pid == pid_a)
        a = e;
      if (e.pid == pid_b)
        b = e;
    }
    if (e.type != RT_EV_DISPATCH)
      continue;

    // Chỉ xét dispatch đầu tiên sau hai release cùng tick.
    if (e.aux == RT_TRACE_EDF && a.pid && b.pid &&
        (a.deadline == b.deadline) == equal_deadline) {
      int choose_a =
        a.deadline < b.deadline || (a.deadline == b.deadline && a.pid < b.pid);
      struct rt_trace_event *expected = choose_a ? &a : &b;
      int correct = e.pid == expected->pid && e.job_id == expected->job_id &&
                    e.deadline == expected->deadline && e.cpu == 0 &&
                    !e.kernel_resume && e.remaining > 0;
      comparisons++;
      order_ok &= correct;
      printf("ORDER tick=%d A=%d dA=%d B=%d dB=%d expected=%d actual=%d [%s]\n",
             (int)e.tick, pid_a, (int)a.deadline, pid_b, (int)b.deadline,
             expected->pid, e.pid, correct ? "PASS" : "FAIL");
    }
    a.pid = b.pid = 0;
  }
  if (count >= 0 && rt_trace_read(count, &e) != 0)
    trace_ok = 0;

  printf("ORDER TRACE: events=%d lost=%d comparisons=%d\n", count, lost,
         comparisons);

  // Lỗi thực sự: không thử lại để che lỗi.
  if (!workers_ok || !trace_ok || !order_ok)
    return report(name, 0);

  // -1 chỉ có nghĩa chưa tạo được tình huống cần kiểm tra.
  if (comparisons == 0) {
    printf("ORDER SETUP: missing simultaneous-release scenario\n");
    return -1;
  }

  return report(name, 1);
}

static int
test_edf_order(int period_a, int period_b, int equal_deadline)
{
  // At 1 ms the two registrations can straddle a tick even after the gate.
  // Retry only missing coverage, never a failed scheduling decision.
  const int attempts = 10;
  for (int attempt = 1; attempt <= attempts; attempt++) {
    int result = test_edf_order_once(period_a, period_b, equal_deadline);

    // Đã có kết quả PASS hoặc lỗi thực sự thì kết thúc ngay.
    if (result >= 0)
      return result;

    printf("ORDER SETUP: attempt %d/%d had no comparison\n", attempt, attempts);
  }

  // Không được coi thiếu tình huống là PASS.
  printf("ORDER SETUP: insufficient coverage after %d attempts\n", attempts);
  return report(
    equal_deadline ? "EDF tie-break by PID" : "EDF earliest deadline", 0);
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
    int deadline_ok = test_edf_order(8, 12, 0);
    int tie_ok = test_edf_order(8, 8, 1);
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
