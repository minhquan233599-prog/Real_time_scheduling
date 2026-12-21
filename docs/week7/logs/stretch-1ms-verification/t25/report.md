# Nghiệm thu workload T25 trên tick 1 ms

Nhánh `dung/stretch-1ms`, nền `7611682`, chạy với thay đổi trong working tree.

## Kết quả trước khi sửa workload

| Vòng | Kết quả toàn suite | Log gốc |
|---:|---|---|
| 1 | PASS | [results.txt](../../run-20261220-233155-T4owa0/results.txt) |
| 2 | PASS | [results.txt](../../run-20261220-234412-6t7IRZ/results.txt) |
| 3 | PASS | [results.txt](../../run-20261220-235635-w9qmUC/results.txt) |
| 4 | PASS | [results.txt](../../run-20261221-000904-Lgpmxf/results.txt) |
| 5 | FAIL | [results.txt](../../run-20261221-002134-MRvNdC/results.txt) |
| 6 | PASS | [results.txt](../../run-20261221-003333-yrXnru/results.txt) |
| 7 | PASS | [results.txt](../../run-20261221-004553-96ClrS/results.txt) |
| 8 | FAIL | [results.txt](../../run-20261221-005547-q7kfT0/results.txt) |
| 9 | PASS | [results.txt](../../run-20261221-010621-ikZdtS/results.txt) |
| 10 | PASS | [results.txt](../../run-20261221-011716-55zi0e/results.txt) |

Tổng cộng 8 PASS, 2 FAIL, 0 chưa hoàn thành. Vòng 5 thiếu coverage T25 trên 1 CPU. Vòng 8 trên 4 CPU dừng ở hiệu chuẩn COMPARE sau ba cửa sổ đo không ổn định, trước khi có trace T25.

## Điều kiện và nguyên nhân

T25 kiểm tra RM chọn B2 trước C1 khi hai job còn budget, đều có thể chạy, A đã hoàn thành và C1 đã thực sự chạy sau khi A1/B1 hoàn thành. Checker yêu cầu dispatch trong tối đa một tick sau release B2. Với cùng input, T24 phải cho kết quả ngược lại theo deadline tuyệt đối. Cả hai trace phải đầy đủ, đúng vòng đời job và không có miss.

Trace RM vòng 5 tính từ release đầu tiên: A2 release ở 40, hết budget ở 46, refill và hoàn thành ở 80. B2 release ở 61 và được dispatch ngay ở 61 khi C1 đang chạy trước đó. Điều kiện A đã hoàn thành chưa đạt. [Trace gốc](../../run-20261221-002134-MRvNdC/cpus1.log) · [Checker](../../run-20261221-002134-MRvNdC/cpus1.order.log)

## Thay đổi và kiểm chứng

Trong `user/rt_compare.c`, tăng budget A từ 6 lên 12 tick để A2 có đủ ngân sách hoàn thành trước B2. Giảm budget C từ 72 xuống 48 để bộ COMPARE vẫn qua admission trên cả EDF và RM. Chu kỳ A/B/C vẫn là 40/60/110 tick, C trì hoãn 48 tick sau gate và công việc mục tiêu vẫn là 1/2/20 tick. Hai policy trong mỗi cặp dùng cùng số block đã hiệu chuẩn. Checker và kernel giữ nguyên.

Chạy 10 lần trên mỗi cấu hình, mỗi lần boot QEMU riêng và chạy cả SAFE, COMPARE. T20–T25 đạt đủ trong 20/20 lượt. [Kết quả từng lượt](run-20261221-012654/results.txt) · [Ví dụ 4 CPU](run-20261221-012654/cpus4-09.order.log)

Từ thư mục gốc, chạy lại bằng `python3 docs/week7/logs/stretch-1ms-verification/t25/repeat.py` (cần pexpect), sau đó `make test`. Script tạo thư mục log mới cho mỗi lần chạy.

## Lượt make test sau cùng

Host, Week 7, usertests và grind đều PASS trên các cấu hình áp dụng. Qua 100 tick, trung bình đo được 1058 µs/tick ở 1 CPU và 1038 µs/tick ở 4 CPU. [Log đầy đủ](full-suite.log) · [Kết quả gốc](../../run-20261221-012949-Xie4kO/results.txt)

Đủ điều kiện nghiệm thu theo phạm vi kiểm chứng lần này. Lỗi hiệu chuẩn lịch sử vẫn là một giới hạn tái lập khi môi trường đo dao động.
