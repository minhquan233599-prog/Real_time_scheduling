# Lập lịch thời gian thực trên xv6-RISC-V

Bài tập lớn môn Hệ điều hành, học kỳ 2026.1 • Đề tài 13 • Nhóm 26112

## Tổng quan đề tài

Trong hệ thống thời gian thực, một job cần hoàn thành trước deadline đã đặt. Đề tài mở rộng xv6-RISC-V để tiếp nhận và lập lịch các tác vụ tuần hoàn theo **EDF** và **RM**. Kernel kiểm tra tải trước khi cho phép đăng ký, giới hạn số tick CPU mỗi job được dùng và ghi lại các lần trễ hạn.

Các tác vụ RT được ghim vào **CPU 0**. Dự án kiểm thử trên QEMU với cả **1 và 4 CPU** để kiểm tra bộ lập lịch khi chỉ có một CPU và khi các tiến trình có thể chạy đồng thời trên nhiều CPU. Trace cho phép đối chiếu thứ tự chọn job, còn biểu đồ Gantt thể hiện các mẫu chạy và các mốc quan trọng.

Bản mở rộng giảm tick danh định từ **100 ms xuống 1 ms** và bổ sung **hard CBS** dưới EDF. Khi server CBS dùng hết ngân sách, kernel chặn server tới mốc cấp lại để các tác vụ khác có thể tiếp tục chạy.

## Phiên bản nộp

| Tag | Nhánh khi chốt | Commit | Nội dung |
| --- | --- | --- | --- |
| [`final`](https://github.com/minhquan233599-prog/Real_time_scheduling/tree/final) | `main` | `b87db5b` | EDF, RM, kiểm soát tiếp nhận, ngân sách và đếm trễ hạn. Tick danh định 100 ms. |
| [`final-extra`](https://github.com/minhquan233599-prog/Real_time_scheduling/tree/final-extra) | `extra-final` | `81282b8` | Giảm tick danh định xuống 1 ms và bổ sung Hard Constant Bandwidth Server (CBS) dưới EDF. |

## Cơ chế lập lịch

- **EDF (Earliest Deadline First)** ưu tiên job có deadline tuyệt đối gần nhất. **RM (Rate Monotonic)** ưu tiên tác vụ có chu kỳ ngắn nhất. Khi bằng mức ưu tiên, bộ lập lịch chọn PID nhỏ hơn.
- **Kiểm soát tiếp nhận** dùng tổng tải đăng ký ∑ C/T ≤ 1. Với RM, kernel kiểm tra thêm thời gian đáp ứng bằng RTA. C là ngân sách CPU, T là chu kỳ, cả hai tính theo tick. Tác vụ tuần hoàn dùng deadline tương đối D = T.
- **Vòng đời job** bắt đầu khi phát hành và được cấp ngân sách. Khi đến chu kỳ mới, job chưa xong được nạp lại ngân sách và giữ định danh cùng deadline cũ. Kernel ghi một lần trễ cho job còn dang dở khi đồng hồ đã qua deadline.
- **Hard CBS** cấp ngân sách Q cho mỗi server với chu kỳ P. Server hết ngân sách bị chặn đến deadline lập lịch để chờ cấp lại. Khi server thức dậy, kernel quyết định giữ hoặc đặt lại ngân sách và deadline theo quy tắc CBS.

| Lời gọi hệ thống | Chức năng |
| --- | --- |
| `sched_setdeadline(period, runtime)` | Đăng ký tác vụ tuần hoàn với T và C. |
| `sched_setpolicy(policy)`, `sched_getpolicy()` | Đổi hoặc đọc chính sách lập lịch hiện hành. |
| `rt_job_done()` | Báo job hiện tại đã hoàn thành. |
| `rt_trace_ctl(...)`, `rt_trace_read(...)` | Điều khiển ghi trace và đọc sự kiện lập lịch. |
| `sched_setcbs(period, runtime)` | Đăng ký server CBS trên `final-extra`. Hai tham số lần lượt là P và Q. |

## Cài đặt và chạy

### 1. Cài công cụ trên Ubuntu hoặc Debian

Cần GNU Make, Bash, trình biên dịch C cho máy chủ và bộ công cụ biên dịch chéo RISC-V. Makefile yêu cầu **QEMU RISC-V từ 7.2**. Kiểm tra phiên bản sau khi cài.

```bash
sudo apt update
sudo apt install git build-essential gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu \
  qemu-system-misc bc python3 python3-venv
qemu-system-riscv64 --version
riscv64-linux-gnu-gcc --version
```

### 2. Lấy mã nguồn và chọn phiên bản

```bash
git clone https://github.com/minhquan233599-prog/Real_time_scheduling.git
cd Real_time_scheduling
git switch --detach final
```

Để dùng bản mở rộng, chọn `git switch --detach final-extra` ở bước này. Nếu repo đã được dùng để build một phiên bản khác, chạy `make clean` sau khi đổi phiên bản để biên dịch lại kernel và ảnh đĩa.

### 3. Build và chạy thử

```bash
make
make qemu CPUS=1
```

Tại shell xv6, chạy thử `rt_compare safe` hoặc `rt_compare compare`. Để thoát QEMU, nhấn `Ctrl+A` rồi nhấn `X`. Dùng `make qemu CPUS=4` để chạy với bốn CPU ảo.

## Kiểm thử và dựng biểu đồ

Chạy các lệnh từ thư mục gốc của repo trên máy chủ. Môi trường Python bên dưới cài các gói trong `requirements.txt` và `pexpect` cho bộ công cụ chạy QEMU.

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt pexpect
```

Chạy `make test` để kiểm tra đầy đủ phiên bản đang mở. Trên `final-extra`, chạy thêm `make test-cbs` để kiểm tra CBS. Các lệnh dựng Gantt đọc log đã có, nên có thể chạy sau khi test tương ứng đạt PASS.

| Lệnh | Nội dung |
| --- | --- |
| `make test` | Kiểm tra EDF/RM trên QEMU với 1 và 4 CPU, chạy 10 vòng W4 trên mỗi cấu hình, kiểm tra trang nhớ và inode trống, rồi chạy hồi quy `usertests` và `grind`. Xem PASS/FAIL trong `results.txt`. |
| `make test-rt-state` | Kiểm tra chuyển trạng thái RT trên máy chủ. |
| `make test-repeat` | Chạy toàn bộ `make test` 10 lượt. |
| `make gantt` | Dựng biểu đồ Gantt EDF/RM từ log của lượt kiểm thử RT đạt PASS. |
| `make benchmark` | Đo thông lượng pipe ping-pong của commit hiện tại, đối chiếu với xv6 gốc trên 1 và 4 CPU. Dùng bản clone có đầy đủ lịch sử Git. |
| `python -m pytest -q` | Chạy kiểm thử Python của bộ mô phỏng. |
| `make test-1ms` | Chạy bộ RT rút gọn T00–T34 và đo tick trên `final-extra`. |
| `make test-cbs` | Kiểm tra đăng ký, ngủ/thức, cách ly giữa CBS và EDF, và hai server CBS tranh CPU trên `final-extra`. Mỗi ca tranh CPU lặp 10 vòng trên từng cấu hình QEMU. |
| `make gantt-cbs` | Dựng Gantt CBS từ log `make test-cbs` trên `final-extra`. |

Trong kịch bản **SAFE**, các job được kiểm tra về vòng đời và deadline. Kịch bản **COMPARE** chạy EDF và RM trên cùng tập tác vụ với cùng số khối tính toán đã hiệu chuẩn, qua đó kiểm tra sự khác biệt về thứ tự chọn job.

## Nơi lưu kết quả

| Loại kết quả | Bản `final` | Bản `final-extra` |
| --- | --- | --- |
| Log RT | `docs/final/tests/run-*/` | `docs/cbs-1ms/logs/rt/run-*/` |
| Log CBS | — | `docs/cbs-1ms/logs/cbs/run-*/` |
| Gantt EDF/RM | `docs/final/gantt/` | `docs/cbs-1ms/gantt/rt/` |
| Gantt CBS | — | `docs/cbs-1ms/gantt/cbs/` |
| Benchmark | `docs/final/benchmark/run-*/` | `docs/cbs-1ms/benchmark/run-*/` |

## Kết quả đã lưu

- **Bản `final`** đạt `make test` trên QEMU với 1 và 4 CPU, gồm kiểm thử RT, `usertests` và `grind`. [Tổng hợp kiểm thử](https://github.com/minhquan233599-prog/Real_time_scheduling/blob/final/docs/final/tests/run-20261221-213753-OKdJK0/results.txt)
- **Bản `final-extra`** đạt `make test` trên cả hai cấu hình. Trung bình trên 100 tick đo được 1,055 ms với 1 CPU và 1,060 ms với 4 CPU. Các ca CBS cách ly và hai server cạnh tranh đều đạt 10/10 lượt trên mỗi cấu hình. [Log RT](https://github.com/minhquan233599-prog/Real_time_scheduling/tree/final-extra/docs/cbs-1ms/logs/rt/run-20261221-223220-xNUiXK) · [Log CBS](https://github.com/minhquan233599-prog/Real_time_scheduling/tree/final-extra/docs/cbs-1ms/logs/cbs/run-20261221-224136-Jhtyf3)

Benchmark pipe ping-pong báo cáo mức giảm thông lượng trung bình so với xv6 gốc trong từng đợt đo, với 6 cặp mẫu trên mỗi cấu hình.

| Phiên bản | CPUS=1 | CPUS=4 | Dữ liệu |
| --- | ---: | ---: | --- |
| `final` | 30,66% | 28,32% | [Benchmark bản bắt buộc](https://github.com/minhquan233599-prog/Real_time_scheduling/tree/final/docs/final/benchmark/run-20261221-220506-5R6k3D) |
| `final-extra` | 13,99% | 26,16% | [Benchmark bản mở rộng](https://github.com/minhquan233599-prog/Real_time_scheduling/tree/final-extra/docs/cbs-1ms/benchmark/run-20261221-224150-2KHaCr) |

## Cấu trúc mã nguồn

| Đường dẫn | Nội dung |
| --- | --- |
| `kernel/proc.c`, `kernel/rt.c` | Chọn tiến trình, quản lý vòng đời job và ngân sách. |
| `kernel/sysproc.c`, `kernel/rttrace.c` | Xử lý lời gọi hệ thống, kiểm soát tiếp nhận và ghi trace. |
| `user/`, `tests/` | Chương trình chạy trong xv6 và ca kiểm thử. |
| `simulator/`, `scripts/` | Mô phỏng tham chiếu, kiểm tra trace, dựng Gantt và đo hiệu năng. |
| `docs/final/`, `docs/cbs-1ms/` | Log kiểm thử, biểu đồ và dữ liệu benchmark của hai bản nộp. |

Dự án phát triển trên nền [xv6-RISC-V của MIT](https://github.com/mit-pdos/xv6-riscv). Điều khoản sử dụng mã nguồn nằm trong [LICENSE](https://github.com/minhquan233599-prog/Real_time_scheduling/blob/final/LICENSE).
