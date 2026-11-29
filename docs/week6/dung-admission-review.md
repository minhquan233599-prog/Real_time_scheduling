# Tuần 6 — Đối chiếu RTA và admission (Dũng)

## 1. Phạm vi và bản code đã kiểm tra

- Commit đã kiểm tra: `36e2e6b` (main, sau khi merge PR #25).
- Mô hình: deadline tương đối D = T, task RT chạy trên CPU 0.
  Với CPUS=4, kết quả chỉ chứng minh xv6 vẫn đúng trong cấu hình
  nhiều CPU, không chứng minh lập lịch RT đa lõi.
- Syscall dùng thứ tự `sched_setdeadline(T, C)`.
- Dũng tự chạy: test tham chiếu Python và ca EDF_ONLY trên xv6.
- Nguồn của 12 ca admission là log do Thành chạy
  (`logs/admission-final-cpus1.log`, `logs/admission-final-cpus4.log`).
  Dũng đối chiếu nội dung hai log, không chạy lại 12 ca.

## 2. Phép tính EDF_ONLY

Tập gồm A (T=5, C=2) và B (T=7, C=4).

- Tổng tải: U = 2/5 + 4/7 = 34/35 < 1, nên EDF chấp nhận.
- RM ưu tiên A vì T_A < T_B. R_A = 2 ≤ 5.
- Với B: R_next = 4 + ceil(R/5) × 2, bắt đầu R = 4.
  Các giá trị là 4 → 6 → 8. Giá trị 8 vượt deadline 7,
  nên RM từ chối B (mã -4).

## 3. Test tham chiếu (simulator)

Lệnh: `python3 -m pytest -q tests/test_reference.py`.
Kết quả: 16 passed, PYTEST_EXIT_CODE=0 (`logs/dung-reference.log`).

Các assertion liên quan:

| Assertion | Ý nghĩa |
|---|---|
| `rta(EDF_ONLY)[0] is False`, giá trị cuối bằng 8 | RTA của B ra 8, vượt 7 |
| `admission(EDF_ONLY, "EDF") == "ACCEPT"` | EDF nhận |
| `admission(EDF_ONLY, "RM") == "REJECT_RTA"` | RM từ chối do RTA |
| `admission(OVERLOAD, ...) == "REJECT_OVERLOAD"` | cả hai từ chối do tổng tải |
| `test_rm_bypass_miss_at_7` | bỏ qua admission thì job B1 miss ở tick 7 |

Lưu ý đơn vị: `rta(SAFE)` và `rta(COMPARE)` trong simulator tính theo
đơn vị gốc, chưa nhân TIME_SCALE = 10.

## 4. Ca EDF_ONLY trên xv6 (Dũng tự chạy)

| Policy | Kết quả của B | Kiểm tra A | CPUS=1 | CPUS=4 |
|---|---|---|---|---|
| RM (1) | expected = -4, actual = -4 | changed = -3, same = 0 | PASS | PASS |
| EDF (0) | expected = 0, actual = 0 | changed = -3, same = 0 | PASS | PASS |

Log: `logs/dung-edf-only-cpus1.log`, `logs/dung-edf-only-cpus4.log`.
Mỗi ô là một lượt chạy. Kết quả khớp simulator.

## 5. Bảng 12 ca admission (nguồn: log của Thành)

A đăng ký trước với T = 5, C = 2 (rc = 0 ở mọi ca). Bảng ghi cấu hình
của B và mã trả về.

| Ca | Policy | T của B | C của B | rc kỳ vọng | CPUS=1 | CPUS=4 | Nội dung |
|---|---|---|---|---|---|---|---|
| 1 | RM (1) | 7 | 4 | -4 | -4, PASS | -4, PASS | RM từ chối EDF_ONLY |
| 2 | EDF (0) | 7 | 4 | 0 | 0, PASS | 0, PASS | EDF nhận EDF_ONLY |
| 3 | EDF (0) | 10 | 6 | 0 | 0, PASS | 0, PASS | EDF nhận U = 1 |
| 4 | RM (1) | 10 | 6 | 0 | 0, PASS | 0, PASS | RM nhận tập harmonic U = 1 |
| 5 | EDF (0) | 10 | 7 | -2 | -2, PASS | -2, PASS | EDF từ chối U = 1,1 |
| 6 | RM (1) | 10 | 7 | -2 | -2, PASS | -2, PASS | RM từ chối U = 1,1 |
| 7 | EDF (0) | 0 | 1 | -1 | -1, PASS | -1, PASS | Chu kỳ bằng 0 |
| 8 | RM (1) | 5 | 0 | -1 | -1, PASS | -1, PASS | Runtime bằng 0 |
| 9 | RM (1) | 5 | 6 | -1 | -1, PASS | -1, PASS | Runtime vượt chu kỳ |
| 10 | EDF (0) | 5 | 3 | 0 | 0, PASS | 0, PASS | EDF nhận hai task cùng chu kỳ |
| 11 | RM (1) | 5 | 3 | 0 | 0, PASS | 0, PASS | RM nhận hai task cùng chu kỳ |
| 12 | RM (1) | 2147483647 | 1 | 0 | 0, PASS | 0, PASS | RM nhận ca có chu kỳ INT_MAX |

Cách đối chiếu hai log của Thành:

- Mỗi log có đúng 12 dòng `CHECK B admission ... [PASS]` và 12 dòng
  `CHECK A registration: changed=-3 same=0 [PASS]`.
- 12 dòng `policy=... B: T=... C=... rc=...` của hai log trùng nhau
  hoàn toàn (đã so bằng `diff`).
- Trong log CPUS=4, một số dòng A bị in dính vào dòng lệnh trên console
  nên không khớp mẫu bắt đầu dòng. Số dòng A (12) và số dòng
  `CHECK A registration` PASS (12) vẫn đủ ở cả hai log.
- Không có `[FAIL]`, `panic:` hoặc `exec ... failed` trong hai log.

Kiểm tra tay một số ca bằng công thức RTA:

- Ca 4: R_B đi 6 → 10 → 10, hội tụ ở 10 ≤ 10, RM nhận.
- Ca 10 và 11: hai task cùng chu kỳ, R_B = 3 + 2 = 5 ≤ 5. Kết quả phụ
  thuộc luật hòa khi chu kỳ bằng nhau.
- Ca 12: R_B = 3 ≤ 2147483647, RM nhận.

## 6. Giới hạn

- Mỗi ô là một lượt chạy, chưa lặp lại nhiều lần.
- A luôn là (T = 5, C = 2). Bộ 12 ca không đổi cấu hình của A.
- Chưa kiểm tra đăng ký đồng thời, thời gian tính RTA trong trường hợp
  xấu nhất và mọi trường hợp số lớn.
- Test tham chiếu và xv6 khớp trên ca EDF_ONLY. Việc xv6 chạy đúng thứ
  tự EDF/RM không thuộc phạm vi tài liệu này.

## 7. Liên kết

- FigJam RTA: [điền link]
- Log của Dũng: `logs/dung-environment.txt`, `logs/dung-build.log`,
  `logs/dung-reference.log`, `logs/dung-edf-only-cpus1.log`,
  `logs/dung-edf-only-cpus4.log`.
