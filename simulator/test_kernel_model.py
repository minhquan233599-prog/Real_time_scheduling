from reference_sim import simulate_kernel


def test_deadline(policy):
    result = simulate_kernel(
        tasks=[("A", 2, 2)],
        policy=policy,
        horizon=2
    )

    expected = [
        (0, "RELEASE", "A1", 0, 2, 2),
        (2, "REFILL", "A1", 0, 2, 2),
        (2, "COMPLETE", "A1", 0, 2, 0),
        (2, "RELEASE", "A2", 2, 4, 2),
    ]

    return (
        result["misses"] == {"A": 0}
        and result["events"] == expected
    )


def test_overrun(policy):
    result = simulate_kernel(
        tasks=[("A", 2, 5)],
        policy=policy,
        horizon=10,
        demand={"A": 3}
    )

    expected = [
        (0, "RELEASE", "A1", 0, 5, 2),
        (5, "REFILL", "A1", 0, 5, 2),
        (6, "MISS", "A1", 0, 5, 1),
        (6, "COMPLETE", "A1", 0, 5, 0),
        (10, "RELEASE", "A2", 10, 15, 2),
    ]

    return (
        result["misses"] == {"A": 1}
        and result["events"] == expected
    )


def main():
    passed = 0
    total = 0

    for policy in ("EDF", "RM"):
        for name, test in [
            ("Completion at deadline", test_deadline),
            ("Overrun and carry-over", test_overrun),
        ]:
            ok = test(policy)
            total += 1
            passed += int(ok)

            print(f"{policy} {name}: {'PASS' if ok else 'FAIL'}")

    print(f"KERNEL MODEL RESULT: {passed}/{total} PASS")
    return 0 if passed == total else 1


if __name__ == "__main__":
    raise SystemExit(main())