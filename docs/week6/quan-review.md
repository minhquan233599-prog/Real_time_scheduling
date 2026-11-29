# Tuần 6 — Kernel Review và Scheduler Regression

## 1. Thông tin

- Thành viên: Quân
- Ngày kiểm thử: 29/11/2026
- Branch: `review/week6-quan`
- Tested commit: `15aec245a87c45cdd2147f81d04b3cc11b4b6228`
- Integration PR: #24

## 2. Review tích hợp RTA

| Nội dung review | Nhận xét |
|---|---|
| Đọc policy | `rt_get_policy_locked()` được gọi khi đang giữ `rt_lock`, tránh lấy khóa lặp lại. |
| Vùng bảo vệ | Kiểm tra admission và `rt_start_locked()` nằm trong cùng vùng giữ `rt_lock`. |
| Xử lý khóa | Các nhánh lỗi đều nhả khóa. Khi admission thất bại, gọi `rt_unbind_if_inactive()`. |
| Task đang active | Cùng cấu hình trả 0, khác cấu hình trả -3, không khởi tạo lại job. |
| Thứ tự kiểm tra | Kiểm tra tổng tải trước RTA. RTA chỉ chạy khi policy là RM. |
| Tính toán RTA | Sắp xếp theo chu kỳ, sử dụng `uint64`, lặp đến khi hội tụ hoặc vượt deadline. |

Kết quả: Chưa phát hiện lỗi logic rõ ràng trong các đoạn code được review.

## 3. Kết quả build và kiểm thử

Clean build bằng `make kernel/kernel fs.img` thành công
với `BUILD_EXIT_CODE=0`.

Thực hiện một lượt kiểm thử trên mỗi cấu hình CPU.

| Nội dung | CPUS=1 | CPUS=4 |
|---|---|---|
| rt_policytest | 1/1 PASS | 1/1 PASS |
| rt_rmtest | 1/1 PASS | 1/1 PASS |
| RM order | PASS | PASS |
| Khôi phục policy | PASS | PASS |
| Trace lost | 0 | 0 |
| Free pages trước test | 32380 | 32380 |
| Free pages sau test | 32380 | 32380 |

Không ghi nhận kernel panic hoặc kết quả [FAIL].

Dòng `exec x failed` trong log CPUS=4 do nhập nhầm
phím X khi thoát QEMU, không ảnh hưởng kết quả kiểm thử.

## 4. Minh chứng

- [Environment](logs/quan-environment.txt)
- [Build](logs/quan-build.log)
- [Regression CPUS=1](logs/quan-regression-cpus1.log)
- [Regression CPUS=4](logs/quan-regression-cpus4.log)
- [PR #24](https://github.com/minhquan233599-prog/Real_time_scheduling/pull/24)


## 5. Lưu ý và giới hạn

- Chưa đo thời gian giữ `rt_lock` trong trường hợp xấu nhất của RTA.
- Chưa kiểm thử chuyên biệt đăng ký đồng thời và toàn bộ
  trường hợp đầu vào số lớn.
- RTA sắp xếp theo chu kỳ, trong khi scheduler RM sử dụng
  thêm PID để phân xử khi cùng chu kỳ.

## 6. Kết luận

Đã hoàn thành review tích hợp RTA vào syscall, kiểm tra
cơ chế khóa, clean build, kiểm thử độc lập trên CPUS=1
và CPUS=4, lưu minh chứng và vẽ FigJam luồng đăng ký RT.

Kết quả kiểm thử: 4/4 PASS. Chưa phát hiện lỗi hồi quy
trong phạm vi các bài test đã thực hiện.
