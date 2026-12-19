#include "kernel/types.h"
#include "kernel/rttrace.h"
#include "user/user.h"

// So sánh kết quả thực tế với kết quả mong đợi.
static int
check(const char *name, int got, int expected)
{
  int ok = got == expected;

  printf("[%s] %s (got=%d expected=%d)\n",
         ok ? "PASS" : "FAIL", name, got, expected);

  return ok;
}

int
main(void)
{
  struct rt_trace_event event;

  // T28: Truyền lệnh điều khiển không hợp lệ.
  int ok = check("T28 | Reject invalid trace command",
                 rt_trace_ctl(99), -1);

  // Khởi tạo phiên ghi trace.
  if (rt_trace_ctl(RT_TRACE_START) != 0) {
    printf("TRACE SUITE: FAIL (start)\n");
    exit(1);
  }

  // T29: Bắt đầu ghi trace lần thứ hai.
  int second = rt_trace_ctl(RT_TRACE_START);

  // Nhường CPU để scheduler tạo sự kiện trace.
  pause(1);

  // T31: Đọc khi trace vẫn đang ghi.
  int during = rt_trace_read(0, &event);

  // Dừng ghi và lấy số lượng sự kiện.
  int count = rt_trace_ctl(RT_TRACE_STOP);

  // Kiểm tra kết quả T29.
  ok &= check("T29 | Reject repeated trace start",
              second, -1);

  // T30: Đọc với index âm.
  ok &= check("T30 | Reject negative trace index",
              rt_trace_read(-1, &event), -1);

  // Kiểm tra kết quả T31.
  ok &= check("T31 | Reject trace read while recording",
              during, -1);

  // Bảo đảm tồn tại sự kiện hợp lệ trước khi kiểm tra T32.
  if (count <= 0 || rt_trace_read(0, &event) != 1) {
    printf("[FAIL] T32 | No readable event at index 0\n");
    printf("TRACE SUITE: FAIL\n");
    exit(1);
  }

  // T32: Truyền địa chỉ bộ nhớ user không hợp lệ.
  struct rt_trace_event *bad =
      (struct rt_trace_event *)~(uint64)0;

  ok &= check("T32 | Reject invalid destination address",
              rt_trace_read(0, bad), -1);

  // T33: Đọc tại vị trí ngay sau sự kiện cuối cùng.
  ok &= check("T33 | Read at end of trace",
              rt_trace_read(count, &event), 0);

  // Tổng kết toàn bộ kiểm thử.
  printf("TRACE SUITE: %s\n", ok ? "PASS" : "FAIL");

  exit(ok ? 0 : 1);
}