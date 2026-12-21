K=kernel
U=user
.DEFAULT_GOAL := all

.PHONY: all
all: $K/kernel fs.img

OBJS = \
  $K/entry.o \
  $K/start.o \
  $K/console.o \
  $K/printk.o \
  $K/uart.o \
  $K/kalloc.o \
  $K/spinlock.o \
  $K/string.o \
  $K/main.o \
  $K/vm.o \
  $K/proc.o \
  $K/rt.o \
  $K/rttrace.o \
  $K/swtch.o \
  $K/trampoline.o \
  $K/trap.o \
  $K/syscall.o \
  $K/sysproc.o \
  $K/bio.o \
  $K/fs.o \
  $K/log.o \
  $K/sleeplock.o \
  $K/file.o \
  $K/pipe.o \
  $K/exec.o \
  $K/sysfile.o \
  $K/kernelvec.o \
  $K/plic.o \
  $K/virtio_disk.o

# riscv64-unknown-elf- or riscv64-linux-gnu-
# perhaps in /opt/riscv/bin
#TOOLPREFIX = 

# Try to infer the correct TOOLPREFIX if not set
ifndef TOOLPREFIX
TOOLPREFIX := $(shell if riscv64-unknown-elf-objdump -i 2>&1 | grep 'elf64-big' >/dev/null 2>&1; \
	then echo 'riscv64-unknown-elf-'; \
	elif riscv64-elf-objdump -i 2>&1 | grep 'elf64-big' >/dev/null 2>&1; \
	then echo 'riscv64-elf-'; \
	elif riscv64-none-elf-objdump -i 2>&1 | grep 'elf64-big' >/dev/null 2>&1; \
	then echo 'riscv64-none-elf-'; \
	elif riscv64-linux-gnu-objdump -i 2>&1 | grep 'elf64-big' >/dev/null 2>&1; \
	then echo 'riscv64-linux-gnu-'; \
	elif riscv64-unknown-linux-gnu-objdump -i 2>&1 | grep 'elf64-big' >/dev/null 2>&1; \
	then echo 'riscv64-unknown-linux-gnu-'; \
	else echo "***" 1>&2; \
	echo "*** Error: Couldn't find a riscv64 version of GCC/binutils." 1>&2; \
	echo "*** To turn off this error, run 'gmake TOOLPREFIX= ...'." 1>&2; \
	echo "***" 1>&2; exit 1; fi)
endif

QEMU = qemu-system-riscv64
MIN_QEMU_VERSION = 7.2

CC = $(TOOLPREFIX)gcc
LD = $(TOOLPREFIX)ld
OBJCOPY = $(TOOLPREFIX)objcopy
OBJDUMP = $(TOOLPREFIX)objdump

# Deterministic builds.
DETFLAGS = -ffile-prefix-map=$(CURDIR)=.

CFLAGS = -Wall -Werror -Wno-unknown-attributes -O -fno-omit-frame-pointer -ggdb -gdwarf-2
CFLAGS += $(DETFLAGS)
CFLAGS += -march=rv64gc
CFLAGS += -std=gnu99
CFLAGS += -MD
CFLAGS += -mcmodel=medany
CFLAGS += -ffreestanding
CFLAGS += -fno-common -nostdlib
CFLAGS += -fno-delete-null-pointer-checks
CFLAGS += -fno-builtin-strncpy -fno-builtin-strncmp -fno-builtin-strlen -fno-builtin-memset
CFLAGS += -fno-builtin-memmove -fno-builtin-memcmp -fno-builtin-log -fno-builtin-bzero
CFLAGS += -fno-builtin-strchr -fno-builtin-exit -fno-builtin-malloc -fno-builtin-putc
CFLAGS += -fno-builtin-free
CFLAGS += -fno-builtin-memcpy -Wno-main
CFLAGS += -fno-builtin-printf -fno-builtin-fprintf -fno-builtin-vprintf
CFLAGS += -I.
CFLAGS += $(shell $(CC) -fno-stack-protector -E -x c /dev/null >/dev/null 2>&1 && echo -fno-stack-protector)

# Disable PIE when possible (for Ubuntu 16.10 toolchain)
ifneq ($(shell $(CC) -dumpspecs 2>/dev/null | grep -e '[^f]no-pie'),)
CFLAGS += -fno-pie -no-pie
endif
ifneq ($(shell $(CC) -dumpspecs 2>/dev/null | grep -e '[^f]nopie'),)
CFLAGS += -fno-pie -nopie
endif

LDFLAGS = -z max-page-size=4096

$K/kernel: $(OBJS) $K/kernel.ld
	$(LD) $(LDFLAGS) -T $K/kernel.ld -o $K/kernel $(OBJS) 
	$(OBJDUMP) -S $K/kernel > $K/kernel.asm
	$(OBJDUMP) -t $K/kernel | sed '1,/SYMBOL TABLE/d; s/ .* / /; /^$$/d' > $K/kernel.sym

$K/%.o: $K/%.S
	$(CC) -march=rv64gc -g $(DETFLAGS) -c -o $@ $<

tags: $(OBJS)
	etags kernel/*.S kernel/*.c

ULIB = $U/ulib.o $U/usys.o $U/printf.o $U/umalloc.o

$U/_rt_compare $U/_rt_w4test $U/_rt_edftest $U/_rt_rmtest: $U/rt_calibrate.o
$U/_rt_edftest $U/_rt_rmtest: $U/rt_preempt.o
$U/_rt_edftest $U/_rt_rmtest $U/_rt_w4test $U/_rt_policytest $U/_rttest: $U/rt_test.o

_%: %.o $(ULIB) $U/user.ld
	$(LD) $(LDFLAGS) -T $U/user.ld -o $@ $(filter %.o,$^)
	$(OBJDUMP) -S $@ > $*.asm
	$(OBJDUMP) -t $@ | sed '1,/SYMBOL TABLE/d; s/ .* / /; /^$$/d' > $*.sym

$U/usys.S : $U/usys.pl
	perl $U/usys.pl > $U/usys.S

$U/usys.o : $U/usys.S
	$(CC) $(CFLAGS) -c -o $U/usys.o $U/usys.S

$U/_forktest: $U/forktest.o $(ULIB)
	# forktest has less library code linked in - needs to be small
	# in order to be able to max out the proc table.
	$(LD) $(LDFLAGS) -N -e main -Ttext 0 -o $U/_forktest $U/forktest.o $U/ulib.o $U/usys.o
	$(OBJDUMP) -S $U/_forktest > $U/forktest.asm

mkfs/mkfs: mkfs/mkfs.c $K/fs.h $K/param.h
	gcc -Wno-unknown-attributes -I. -o mkfs/mkfs mkfs/mkfs.c

# Prevent deletion of intermediate files, e.g. cat.o, after first build, so
# that disk image changes after first build are persistent until clean.  More
# details:
# http://www.gnu.org/software/make/manual/html_node/Chained-Rules.html
.PRECIOUS: %.o

UPROGS=\
	$U/_cat\
	$U/_echo\
	$U/_forktest\
	$U/_grep\
	$U/_init\
	$U/_kill\
	$U/_ln\
	$U/_ls\
	$U/_mkdir\
	$U/_rm\
	$U/_sh\
	$U/_stressfs\
	$U/_usertests\
	$U/_grind\
	$U/_wc\
	$U/_zombie\
	$U/_logstress\
	$U/_forphan\
	$U/_dorphan\
	$U/_sync\
	$U/_rttest\
	$U/_rtstress\
	$U/_rt_job_smoke\
	$U/_rt_cbstest\
	$U/_rt_w4test\
	$U/_rt_edftest\
	$U/_rt_policytest\
	$U/_rt_compare\
	$U/_rt_rmtest\
	$U/_rt_admitprobe\
	$U/_rt_tracetest

fs.img: mkfs/mkfs README $(UPROGS)
	mkfs/mkfs fs.img README $(UPROGS)

-include kernel/*.d user/*.d

clean: 
	rm -f *.tex *.dvi *.idx *.aux *.log *.ind *.ilg \
	*/*.o */*.d */*.asm */*.sym \
	$K/kernel fs.img \
	mkfs/mkfs .gdbinit \
        $U/usys.S \
	$(UPROGS)

# try to generate a unique GDB port
GDBPORT = $(shell expr `id -u` % 5000 + 25000)
# QEMU's gdb stub command line changed in 0.11
QEMUGDB = $(shell if $(QEMU) -help | grep -q '^-gdb'; \
	then echo "-gdb tcp::$(GDBPORT)"; \
	else echo "-s -p $(GDBPORT)"; fi)
ifndef CPUS
CPUS := 3
endif

QEMUOPTS = -machine virt -bios none -kernel $K/kernel -m 128M -smp $(CPUS) -nographic
QEMUOPTS += -global virtio-mmio.force-legacy=false
QEMUOPTS += -drive file=fs.img,if=none,format=raw,id=x0
QEMUOPTS += -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0

qemu: check-qemu-version $K/kernel fs.img
	$(QEMU) $(QEMUOPTS)

.gdbinit: .gdbinit.tmpl-riscv
	sed "s/:1234/:$(GDBPORT)/" < $^ > $@

qemu-gdb: $K/kernel .gdbinit fs.img
	@echo "*** Now run 'gdb' in another window." 1>&2
	$(QEMU) $(QEMUOPTS) -S $(QEMUGDB)

print-gdbport:
	@echo $(GDBPORT)

QEMU_VERSION := $(shell $(QEMU) --version | head -n 1 | sed -E 's/^QEMU emulator version ([0-9]+\.[0-9]+)\..*/\1/')
check-qemu-version:
	@if [ "$(shell echo "$(QEMU_VERSION) >= $(MIN_QEMU_VERSION)" | bc)" -eq 0 ]; then \
		echo "ERROR: Need qemu version >= $(MIN_QEMU_VERSION)"; \
		exit 1; \
	fi

.PHONY: fmt
fmt:
	clang-format -i $(wildcard kernel/*.[ch] user/*.[ch] mkfs/*.c)

.PHONY: test-rt-state
test-rt-state:
	python3 scripts/test_rt_kernel.py

.PHONY: test
test:
	+bash scripts/test_inodes.sh

.PHONY: test-cbs
test-cbs: all
	@set -eu; \
	mkdir -p docs/cbs-1ms/logs/cbs; \
	dir=$$(mktemp -d "docs/cbs-1ms/logs/cbs/run-$$(date +%Y%m%d-%H%M%S)-XXXXXX"); \
	printf 'CBS LOG DIR: %s\n' "$$dir"; \
	python3 scripts/test_rt_kernel.py > "$$dir/host.log" || { cat "$$dir/host.log"; exit 1; }; \
	cat "$$dir/host.log"; \
	failed=0; \
	for cpu in 1 4; do \
		CPUS=$$cpu CBS_LOG="$$dir/cpus$$cpu.log" python3 -u test-xv6.py '^test_rt_cbs$$' || failed=1; \
	done; \
	exit "$$failed"

.PHONY: gantt-cbs
gantt-cbs:
	python3 scripts/plot_rt_gantt.py --cbs $(if $(CBS_LOG_DIR),"$(CBS_LOG_DIR)")

.PHONY: test-1ms
test-1ms: all
	@bash -ec 'set -o pipefail; \
		dirty=False; if [[ -n "$$(git status --porcelain)" ]]; then dirty=True; fi; \
		mkdir -p docs/cbs-1ms/logs/rt; \
		dir=$$(mktemp -d "docs/cbs-1ms/logs/rt/run-$$(date +%Y%m%d-%H%M%S)-XXXXXX"); \
		echo "LOG DIR: $$dir"; \
		if python3 scripts/test_rt_kernel.py 2>&1 | tee "$$dir/host.log"; then \
			echo "HOST KERNEL TESTS: PASS" | tee "$$dir/results.txt"; \
		else \
			echo "HOST KERNEL TESTS: FAIL" | tee "$$dir/results.txt"; exit 1; \
		fi; \
		failed=0; \
		for cpu in 1 4; do \
			if CPUS=$$cpu RT_HOST_CHECKED=1 RT_SUITE_DIRTY=$$dirty \
			RT_SUITE_LOG="$$dir/cpus$$cpu.log" python3 -u test-xv6.py rt_1ms \
				2>&1 | tee "$$dir/cpus$$cpu-summary.log"; then \
				result=PASS; \
			else \
				result=FAIL; failed=1; \
			fi; \
			echo "1 ms core CPUS=$$cpu: $$result" | tee -a "$$dir/results.txt"; \
		done; \
		if (( failed )); then \
			echo "1 ms core: FAIL" | tee -a "$$dir/results.txt"; exit 1; \
		fi; \
		echo "1 ms core: PASS" | tee -a "$$dir/results.txt"'

.PHONY: test-repeat
test-repeat:
	@failed=0; \
	for run in 1 2 3 4 5 6 7 8 9 10; do \
		printf '\n=== make test %s/10 ===\n' "$$run"; \
		if $(MAKE) test; then \
			printf '[PASS] Lượt %s/10\n' "$$run"; \
		else \
			printf '[FAIL] Lượt %s/10\n' "$$run"; \
			failed=1; \
		fi; \
	done; \
	exit "$$failed"

.PHONY: benchmark
benchmark:
	@bash -eu -o pipefail -c '\
		candidate=$$(git rev-parse --verify HEAD); \
		mkdir -p docs/cbs-1ms/benchmark; \
		log_dir=$$(mktemp -d "docs/cbs-1ms/benchmark/run-$$(date +%Y%m%d-%H%M%S)-XXXXXX"); \
		printf "BENCHMARK LOG DIR: %s\n" "$$log_dir"; \
		for cpus in 1 4; do \
			out="$$log_dir/cpus$$cpus"; \
			mkdir -p "$$out"; \
			printf "\n[RUN] Benchmark CPUS=%s\n" "$$cpus"; \
			python3 -u scripts/benchmark_stock.py --candidate "$$candidate" \
				--cpus "$$cpus" --out "$$out" 2>&1 | tee "$$out/summary.log"; \
		done'

.PHONY: gantt
gantt:
	@set -e; \
	log_dir="$(LOG_DIR)"; \
	if [ -z "$$log_dir" ]; then \
		result_file=$$(grep -lEx '(1 ms core|WEEK 7 SUITE): PASS' \
			docs/cbs-1ms/logs/rt/run-*/results.txt 2>/dev/null | sort | tail -n 1); \
		if [ -z "$$result_file" ]; then \
			printf 'Chưa tìm thấy lượt kiểm thử RT đã PASS trong docs/cbs-1ms/logs/rt. Có thể chỉ định LOG_DIR.\n' >&2; \
			exit 1; \
		fi; \
		log_dir=$$(dirname "$$result_file"); \
	fi; \
	printf 'Dùng log: %s\n' "$$log_dir"; \
	figure_dir="docs/cbs-1ms/gantt/rt/$$(basename "$$log_dir")"; \
	for cpus in 1 4; do \
		out="$$figure_dir/cpus$$cpus"; \
		mkdir -p "$$out"; \
		status=0; \
		python3 scripts/plot_rt_gantt.py "$$log_dir/cpus$$cpus.log" \
			--out "$$out" >"$$out/checker.log" 2>&1 || status=$$?; \
		cat "$$out/checker.log"; \
		if [ "$$status" -ne 0 ]; then exit "$$status"; fi; \
	done
