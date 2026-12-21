#include "kernel/types.h"
#include "user/user.h"

static void probe(int policy, int period_b, int runtime_b,
                  const char *expected);

int
main(int argc, char *argv[])
{
  int original = sched_getpolicy();

  if ((argc != 2 && argc != 4 && argc != 5) ||
      (argv[1][0] < '0' || argv[1][0] > '9')) {
    fprintf(
      2,
      "usage: rt_admitprobe <policy-id> [period-b runtime-b [expected-rc]]\n");
    exit(1);
  }

  int policy = atoi(argv[1]);
  int period_b = argc >= 4 ? atoi(argv[2]) : 7;
  int runtime_b = argc >= 4 ? atoi(argv[3]) : 4;
  if (original < 0 || sched_setpolicy(policy) != 0) {
    fprintf(2, "cannot select policy\n");
    exit(1);
  }

  // Chỉ tiến trình con đăng ký RT. Cha khôi phục policy sau khi con thoát.
  int worker = fork();
  if (worker == 0)
    probe(policy, period_b, runtime_b, argc == 5 ? argv[4] : 0);
  int status = -1;
  int ok = worker > 0 && wait(&status) == worker && status == 0;
  int restored = sched_setpolicy(original) == 0;
  printf("CHECK restore policy: %s\n", restored ? "PASS" : "FAIL");
  exit(ok && restored ? 0 : 1);
}

static void
probe(int policy, int period_b, int runtime_b, const char *arg)
{
  int gate[2];
  char ready = 'A';
  if (pipe(gate) < 0) {
    fprintf(2, "cannot create pipe\n");
    exit(1);
  }

  int pid = fork();
  if (pid < 0) {
    fprintf(2, "fork failed\n");
    exit(1);
  }

  if (pid == 0) {
    close(gate[1]);

    if (read(gate[0], &ready, 1) != 1)
      exit(100); // Lỗi chuẩn bị test.

    close(gate[0]);

    int rc = sched_setdeadline(period_b, runtime_b);

    // Trả kết quả admission về cho tiến trình cha.
    exit(rc);
  }

  close(gate[0]);
  int rc = sched_setdeadline(5, 2);
  printf("policy=%d A: T=5 C=2 rc=%d\n", policy, rc);

  if (rc == 0 && write(gate[1], &ready, 1) != 1)
    rc = -1;
  close(gate[1]);

  int status;

  if (wait(&status) != pid || rc != 0)
    exit(1);

  if (status == 100)
    exit(1);

  // In kết quả admission của B.
  printf("policy=%d B: T=%d C=%d rc=%d\n", policy, period_b, runtime_b, status);

  if (arg) {
    int expected = arg[0] == '-' ? -atoi(arg + 1) : atoi(arg);

    int pass = status == expected;

    printf("CHECK B admission: expected=%d actual=%d [%s]\n", expected, status,
           pass ? "PASS" : "FAIL");

    if (!pass)
      exit(1);
  }

  int changed = sched_setdeadline(5, 3);
  int same = sched_setdeadline(5, 2);
  int pass = changed == -3 && same == 0;
  printf("CHECK A registration: changed=%d same=%d [%s]\n", changed, same,
         pass ? "PASS" : "FAIL");
  if (!pass)
    exit(1);
  exit(0);
}
