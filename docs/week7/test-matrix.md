# Ma trận kiểm thử tuần 7

Điền commit và link log của lần nghiệm thu chung sau khi chạy.

- Commit nghiệm thu
- Log CPUS=1
- Log CPUS=4

T01–T12 dùng đúng các lệnh trong log admission tuần 6. Với mỗi lệnh, kiểm tra cả `CHECK B admission` và `CHECK A registration` đều PASS. Cột CPU ghi kết quả từ commit nghiệm thu chung.

| Mã | Ca kiểm thử | Lệnh hoặc dấu hiệu PASS | CPUS=1 | CPUS=4 |
| --- | --- | --- | --- | --- |
| T01 | RM từ chối bộ EDF_ONLY | `rt_admitprobe 1 7 4 -4` | | |
| T02 | EDF nhận bộ EDF_ONLY | `rt_admitprobe 0 7 4 0` | | |
| T03 | EDF nhận bộ tải bằng 1 | `rt_admitprobe 0 10 6 0` | | |
| T04 | RM nhận bộ tải bằng 1 | `rt_admitprobe 1 10 6 0` | | |
| T05 | EDF từ chối bộ quá tải | `rt_admitprobe 0 10 7 -2` | | |
| T06 | RM từ chối bộ quá tải | `rt_admitprobe 1 10 7 -2` | | |
| T07 | Từ chối chu kỳ bằng 0 | `rt_admitprobe 0 0 1 -1` | | |
| T08 | Từ chối runtime bằng 0 | `rt_admitprobe 1 5 0 -1` | | |
| T09 | Từ chối runtime lớn hơn chu kỳ | `rt_admitprobe 1 5 6 -1` | | |
| T10 | EDF nhận hai task cùng chu kỳ | `rt_admitprobe 0 5 3 0` | | |
| T11 | RM nhận hai task cùng chu kỳ | `rt_admitprobe 1 5 3 0` | | |
| T12 | RM nhận chu kỳ INT_MAX hợp lệ | `rt_admitprobe 1 2147483647 1 0` | | |
| T13 | Release đúng mốc chu kỳ và đúng job ID | `rt_w4test 10` · `CHECK release: PASS` | | |
| T14 | Budget giảm đúng và về 0 | `rt_w4test 10` · `CHECK budget transitions: PASS` | | |
| T15 | Job bình thường có bộ đếm miss bằng 0 | `rt_w4test 10` · `CHECK normal jobs have zero misses: PASS` | | |
| T16 | Job hoàn thành ở tick deadline D có bộ đếm bằng 0 | `rt_w4test 10` · `CHECK completion at deadline has zero misses: PASS` | | |
| T17 | Job còn dang dở được ghi miss ở tick D+1 | `rt_w4test 10` · `CHECK miss occurs after deadline: PASS` | | |
| T18 | Cấp lại budget giữ nguyên job dang dở | `rt_w4test 10` · `CHECK deadline miss and carry-over: PASS` | | |
| T19 | Hai job trễ liên tiếp của cùng PID được đếm riêng | `rt_w4test 10` · `CHECK cumulative miss counter: PASS` và `CHECK two late jobs counted once each: PASS` | | |
| T20 | SAFE dưới EDF | Checker · vòng đời hợp lệ, miss bằng 0 | | |
| T21 | SAFE dưới RM | Checker · vòng đời hợp lệ, miss bằng 0 | | |
| T22 | COMPARE dưới EDF | Checker · vòng đời hợp lệ, miss bằng 0 | | |
| T23 | COMPARE dưới RM | Checker · vòng đời hợp lệ, miss bằng 0 | | |
| T24 | EDF chọn C1 tại tick 40 | Checker · `EDF ORDER` PASS | | |
| T25 | RM chọn B2 tại tick 40 | Checker · `RM ORDER` PASS | | |

T13–T19 dùng chung một lần chạy `rt_w4test 10` trên mỗi cấu hình. Kết quả tổng cần có `W4 SUITE: PASS`. T20–T25 dùng log có cả `rt_compare safe` và `rt_compare compare`, đưa qua `python3 scripts/check_rt_order.py <log>`. Kiểm tra hiệu chuẩn trong log QEMU nếu workload không tạo được trace.

Lưu kết quả stress, `usertests`, `grind`, kiểm tra tài nguyên và benchmark với cùng mã commit nghiệm thu.
