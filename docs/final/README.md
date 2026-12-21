# Kết quả kiểm thử bản nộp

Chạy các lệnh dưới đây từ thư mục gốc của repo.

| Lệnh | Thư mục đầu ra | Nội dung |
| --- | --- | --- |
| `make test` | `tests/run-*/` | Tổng kết `results.txt`, log RT, kiểm tra trang nhớ và inode, log `usertests` và `grind` |
| `make benchmark` | `benchmark/run-*/cpus{1,4}/` | Dữ liệu CSV, thống kê và biểu đồ so sánh xv6 gốc với commit `HEAD` |
| `make gantt` | `gantt/<tên-lượt-test>/cpus{1,4}/` | Biểu đồ EDF/RM và kết quả checker cho từng cấu hình CPU |

`make gantt` mặc định lấy lượt mới nhất trong `tests/` có bộ kiểm thử RT đạt PASS. Xem `results.txt` để xác nhận kết quả hồi quy khi chọn log cho bản nộp. Để chọn một lượt cụ thể, chạy `make gantt LOG_DIR=docs/final/tests/<tên-lượt-test>`.

Log RT ghi mã commit và trạng thái cây làm việc tại thời điểm chạy. CSV benchmark ghi mã commit của từng bản xv6 được đo.
