# Lập lịch thời gian thực trên xv6-RISC-V

**Bài tập lớn môn Hệ điều hành – Học kỳ 2026.1**

**Đề tài 13: Real-Time Scheduling**

## Bối cảnh

Trong các hệ thống thời gian thực, tác vụ không chỉ cần thực hiện đúng
mà còn phải hoàn thành trong thời hạn quy định (deadline).

Cơ chế lập lịch mặc định của xv6 chưa đáp ứng yêu cầu này. Vì vậy,
đề tài tập trung mở rộng bộ lập lịch của xv6 nhằm hỗ trợ các tác vụ
thời gian thực có chu kỳ.

## Giải pháp

Triển khai hai thuật toán lập lịch trong nhân hệ điều hành xv6:

- **Earliest Deadline First (EDF):** Ưu tiên tác vụ có thời hạn
  hoàn thành gần nhất.
- **Rate Monotonic (RM):** Ưu tiên tác vụ có chu kỳ ngắn hơn.

Bổ sung cơ chế kiểm soát tiếp nhận tác vụ (Admission Control),
quản lý thời gian thực thi, phát hiện tác vụ quá hạn và ghi lại
các sự kiện lập lịch.

Xây dựng bộ mô phỏng bằng Python để đối chiếu kết quả thực thi
trên xv6 và biểu diễn quá trình lập lịch bằng biểu đồ Gantt.

## Kết quả

- Triển khai hai thuật toán EDF và RM trên xv6-RISC-V.
- Xây dựng bộ mô phỏng tham chiếu và các chương trình kiểm thử.
- Hai kịch bản kiểm thử SAFE và COMPARE đều đạt PASS trên QEMU
  với cấu hình 1 CPU và 4 CPU.
- Thu thập dữ liệu phục vụ phân tích và so sánh hai thuật toán.