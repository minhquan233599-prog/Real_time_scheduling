# Hard CBS trên xv6

Tick của nhánh này là 100 ms. `sched_setcbs(period, budget)` đăng ký một server
EDF trên CPU 0. Hai tham số có đơn vị tick. Admission tính cả reservation CBS
lẫn tác vụ EDF thường.

| Mã trả về | Ý nghĩa |
| --- | --- |
| `0` | Đăng ký thành công hoặc gọi lại với cùng thông số và chế độ |
| `-1` | Tham số ngoài miền `0 < budget <= period` |
| `-2` | Tổng mức sử dụng vượt khả năng CPU RT |
| `-3` | Đổi tham số hoặc chế độ của tiến trình RT đang hoạt động |
| `-4` | Đăng ký CBS khi hệ thống dùng RM |

Khi hết budget, server bị chặn tới deadline lập lịch của nó. Tại mốc đó, kernel
cấp lại budget và đặt deadline mới. Trường `deadline` của trace chứa deadline
của server đối với CBS và deadline của job đối với EDF/RM thường. Server CBS
dùng cơ chế ngủ/thức của xv6. `rt_job_done()` trả `-1` cho server CBS.

`make test-cbs` ghi log vào `docs/cbs/logs/run-*/`. Bộ test kiểm tra quy tắc
ngủ/thức trên host, các mã trả về trên xv6 và chạy kịch bản cách ly 10 lần trên
mỗi cấu hình QEMU. Trace cho thấy server hết budget, tác vụ EDF đối chứng hoàn
thành đúng hạn và server được nạp lại ở mốc đã hẹn.

Trace CSV của vòng đầu được ghi trong `cpus1.log` và `cpus4.log`.
`make gantt-cbs` lấy lượt mới nhất có trace và PASS trên cả hai cấu hình rồi
vẽ hai SVG trong `docs/cbs/gantt/<tên-lượt-chạy>/`. Để chọn lượt cụ thể, dùng
`make gantt-cbs CBS_LOG_DIR=docs/cbs/logs/<tên-lượt-chạy>`.

Để chạy bộ EDF/RM và kiểm tra tài nguyên mà bỏ qua hồi quy xv6 gốc:

```bash
SKIP_REGRESSION=1 RT_LOG_ROOT=docs/cbs/logs/regression make test
```
