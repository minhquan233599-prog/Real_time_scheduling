# Bản tích hợp hard CBS và tick 1 ms

Nhánh `extra/1ms_cbs_integration` chạy hard CBS dưới EDF trên CPU 0 với tick
1 ms. Kết quả của bản tích hợp nằm trong thư mục này. Để xem kết quả của hai
bản độc lập, mở `docs/1ms/` trên nhánh `extra/1ms-test` hoặc `docs/cbs/` trên
nhánh `extra/cbs-integration`.

| Lệnh | Kết quả |
| --- | --- |
| `make test-cbs` | `logs/cbs/run-*/` có log host và 10 vòng cách ly CPU trên mỗi cấu hình QEMU |
| `make test-1ms` | `logs/rt/run-*/` có bộ RT T00–T34, gồm script kiểm tra thứ tự EDF/RM |
| `make test` | `logs/rt/run-*/` có bộ kiểm thử đầy đủ và kiểm tra tài nguyên |
| `make gantt-cbs` | `gantt/cbs/<tên-lượt>/` có biểu đồ từ trace CBS đã PASS |
| `make gantt` | `gantt/rt/<tên-lượt>/` có biểu đồ và checker EDF/RM |
| `make benchmark` | `benchmark/run-*/` so sánh xv6 gốc với commit `HEAD` |

Trong bài cách ly với tick 1 ms, server A đăng ký `Q=8, P=40` và tác vụ
EDF B đăng ký `C=12, T=80`. Băng thông đăng ký cộng lại là 35% trên CPU 0.
Trace kiểm tra B hoàn thành đúng hạn khi A bị chặn, sau đó A được nạp lại đúng
mốc. Tiêu đề Gantt CBS đọc độ dài tick danh định từ log.

Bộ `make test-cbs` cũng chạy ca ngủ/thức trên mỗi cấu hình QEMU. Các dòng
`CBS WAKE TRACE` ghi lại một lần giữ nguyên budget và deadline, cùng một lần
khởi tạo lại theo quy tắc CBS. Ca này có kết quả riêng `CBS sleep/wakeup: PASS`.

Ca `CBS two servers` chạy 10 vòng riêng trên mỗi cấu hình. A có `Q=8, P=40`,
B có `Q=12, P=80`, và cả hai luôn còn việc sau khi mở cổng. Trace xác nhận B
được chọn trong lúc A có hạn chót sớm hơn nhưng đang bị chặn do hết budget.
Checker cũng kiểm tra budget và mốc nạp lại riêng của cả hai server.
