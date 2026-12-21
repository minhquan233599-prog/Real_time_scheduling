# Kết quả nhánh tick 1 ms

Chạy các lệnh sau từ thư mục gốc của repo trên nhánh `extra/1ms-test`.

| Lệnh | Đầu ra | Phạm vi |
| --- | --- | --- |
| `make test-1ms` | `logs/run-*/` | Kiểm thử RT T00–T34 trên 1 và 4 CPU, gồm đo tick và 10 vòng W4 trên mỗi cấu hình |
| `make test` | `logs/run-*/` | Bộ kiểm thử đầy đủ, gồm kiểm tra tài nguyên và các bài hồi quy |
| `make gantt` | `gantt/<tên-lượt-test>/` | SVG có chú giải tiếng Việt và log checker |
| `make benchmark` | `benchmark/run-*/` | Dữ liệu CSV, thống kê và biểu đồ so sánh xv6 gốc với commit `HEAD` |

Mỗi lượt kiểm thử có `results.txt` và log riêng cho từng cấu hình CPU. `make gantt` lấy lượt RT PASS mới nhất có `results.txt`. Với log cũ hoặc để chọn một lượt cụ thể, dùng `make gantt LOG_DIR=docs/1ms/logs/<tên-lượt-test>`.

[Kết quả bản nộp](../final/README.md) thuộc nhánh `thanh/fixed-workload`.
