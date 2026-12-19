#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/riscv.h"
#include "user/user.h"
#include "user/rt_workload.h"

#define CAL_MIN_TICKS  (20 * CAL_SCALE)
#define CAL_MAX_BLOCKS 1048576
#define CAL_SAMPLES    3
#define CAL_ATTEMPTS   3

struct calibration {
  int blocks;
  int minimum;
  int maximum;
  int total;
  int attempts;
  int slowest;
};

// Vòng lặp dùng chung, không đặt static vì rt_compare.c cần gọi.
void
run_blocks(int blocks)
{
  volatile uint value = 1;
  for (int block = 0; block < blocks; block++) {
    for (int n = 0; n < 10000; n++)
      value = value * 1664525U + 1013904223U;
  }
}

// Đọc đủ thông điệp qua pipe.
static int
read_full(int fd, void *buffer, int size)
{
  char *p = buffer;
  int received = 0;
  while (received < size) {
    int n = read(fd, p + received, size - received);
    if (n <= 0)
      return -1;
    received += n;
  }
  return 0;
}

// Đo thời gian trôi qua, không phải thời gian CPU chính xác.
static int
measure_blocks(int blocks)
{
  uint64 start = r_time();

  run_blocks(blocks);

  uint64 elapsed = r_time() - start;

  // Chuyển sang đơn vị 1/1000 tick.
  uint64 scaled = elapsed * CAL_SCALE / TIMER_INTERVAL;

  if (scaled > 2147483647ULL)
    return -1;

  return (int)scaled;
}

static int
calibration_stable(int minimum, int maximum)
{
  int spread = maximum - minimum;

  return spread <= 2 * CAL_SCALE ||
         (uint64)spread * 100 <= (uint64)maximum * 10;
}

// Trả 0 khi thành công, -1 khi thất bại; kết quả qua hai con trỏ.
int
calibrate(int *measured_blocks, int *maximum_ticks)
{
  int channel[2];
  if (pipe(channel) < 0)
    return -1;
  int pid = fork();
  if (pid < 0) {
    close(channel[0]);
    close(channel[1]);
    return -1;
  }
  if (pid == 0) {
    close(channel[0]);
    // Đăng ký RT để chạy trên CPU RT với budget đủ lớn cho phép đo.
    if (sched_setdeadline(100000, 10000) != 0)
      exit(1);
    struct calibration c;
    c.blocks = 1024;
    c.minimum = -1;
    c.maximum = 0;
    c.total = 0;
    for (;;) {
      int elapsed = measure_blocks(c.blocks);
      if (elapsed < 0)
        exit(2);
      if (elapsed >= CAL_MIN_TICKS)
        break;
      if (c.blocks >= CAL_MAX_BLOCKS)
        exit(2);
      c.blocks *= 2;
    }
    c.slowest = 0;
    // Thử lại cửa sổ đo nếu dao động; tối đa ba cửa sổ, không nới ngưỡng.
    for (c.attempts = 1; c.attempts <= CAL_ATTEMPTS; c.attempts++) {
      c.minimum = -1;
      c.maximum = 0;
      c.total = 0;
      for (int i = 0; i < CAL_SAMPLES; i++) {
        int elapsed = measure_blocks(c.blocks);
        if (elapsed <= 0)
          exit(2);
        if (c.minimum < 0 || elapsed < c.minimum)
          c.minimum = elapsed;
        if (elapsed > c.maximum)
          c.maximum = elapsed;
        c.total += elapsed;
        if (elapsed > c.slowest)
          c.slowest = elapsed;
      }
      if (calibration_stable(c.minimum, c.maximum) ||
          c.attempts == CAL_ATTEMPTS)
        break;
    }
    // Preserve the slowest sample across all attempted windows.

    int sent = write(channel[1], &c, sizeof(c));
    close(channel[1]);
    exit(sent == sizeof(c) ? 0 : 3);
  }
  close(channel[1]);
  struct calibration c;
  int received = read_full(channel[0], &c, sizeof(c));
  close(channel[0]);
  int status = -1;
  int got = wait(&status);
  // Con thoát hoàn toàn để giải phóng đăng ký RT trước workload.
  if (received < 0 || got != pid || status != 0)
    return -1;
  if (c.blocks <= 0 || c.minimum <= 0 || c.maximum < c.minimum)
    return -1;
  printf("CAL: blocks=%d samples=%d total_milliticks=%d min=%d max=%d\n",
         c.blocks, CAL_SAMPLES, c.total, c.minimum, c.maximum);
  printf("CAL ATTEMPTS: %d/%d\n", c.attempts, CAL_ATTEMPTS);
  if (!calibration_stable(c.minimum, c.maximum)) {
    printf("CALIBRATION: FAIL (unstable measurements)\n");
    return -1;
  }
  *measured_blocks = c.blocks;
  *maximum_ticks = c.slowest;
  printf("CAL SLOWEST: milliticks=%d across all windows\n", c.slowest);
  printf("CALIBRATION: PASS\n");
  return 0;
}

// Convert target computation time into fixed blocks.
int
blocks_for_ticks(int target_ticks)
{
  int measured_blocks = 0;
  int maximum_time = 0;

  if (target_ticks <= 0)
    return -1;

  if (calibrate(&measured_blocks, &maximum_time) < 0)
    return -1;

  if (measured_blocks <= 0 || maximum_time <= 0)
    return -1;

  uint64 numerator = (uint64)measured_blocks * target_ticks * CAL_SCALE;

  uint64 amount = numerator / (uint64)maximum_time;

  if (amount < 1 || amount > 100000000)
    return -1;

  return (int)amount;
}