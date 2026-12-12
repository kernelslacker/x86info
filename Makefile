VERSION := $(shell git describe --tags --always --dirty 2>/dev/null || date +%Y-%m-%d)

include flags.mk

CFLAGS = -DVERSION="$(VERSION)" -I. -Iinclude $(COMMON_CFLAGS)

LDFLAGS = -Wl,-z,relro,-z,now

# libpci is optional; "make LIBPCI=" builds without it.
ifdef STATIC_LIBPCI
LIBPCI = -Wl,-Bstatic -lpci -Wl,-Bdynamic -lz
else
LIBPCI ?= $(shell pkg-config --libs libpci 2>/dev/null)
endif

ifneq ($(strip $(LIBPCI)),)
CFLAGS += -DHAVE_LIBPCI $(shell pkg-config --cflags libpci 2>/dev/null)
endif

DEPDIR = .deps
BUILD_FLAGS = $(DEPDIR)/build-flags

SHELL = /bin/sh

V	= @
Q	= $(V:1=)
QUIET_CC = $(Q:@=@echo    '  CC '$@;)

all: x86info lsmsr

.PHONY: FORCE
FORCE:

$(BUILD_FLAGS): FORCE
	$(call record_flags,CC CFLAGS SAN_FLAGS LDFLAGS LIBPCI)

.PHONY: lsmsr check check-asan check-qemu record clean tarball sparse cscope scan tags coverity

X86INFO_HEADERS = \
	$(wildcard *.h) \
	$(wildcard include/*.h) \
	$(wildcard vendors/*/*.h)

X86INFO_SRC = \
	$(wildcard *.c)	\
	$(wildcard vendors/*/*.c) \
	$(wildcard lsmsr/*.c)

X86INFO_OBJS = $(sort $(patsubst %.c,%.o,$(wildcard *.c))) \
	$(sort $(patsubst %.c,%.o,$(wildcard vendors/*/*.c)))

x86info: $(X86INFO_OBJS)
	$(QUIET_CC)$(CC) $(CFLAGS) $(LDFLAGS) -o x86info $(X86INFO_OBJS) \
	    $(LIBPCI)

CHECK_BIN = tests/build/x86info
SAN_FLAGS = -fsanitize=address,undefined -fno-sanitize-recover=undefined \
	    -fno-omit-frame-pointer

# Unit tests, each built from its test source plus the code it covers.
UNIT_TESTS = psb opts mptable cpulist lsmsr cpudev vendor mhz
UNIT_SRC_psb = tests/test-psb.c vendors/amd/dumppsb.c
UNIT_SRC_opts = tests/test-opts.c cpulist.c
UNIT_SRC_mptable = tests/test-mptable.c mptable.c signature.c
UNIT_SRC_cpulist = tests/test-cpulist.c cpulist.c
UNIT_SRC_lsmsr = tests/test-lsmsr.c lsmsr/lsmsr-opts.c
UNIT_SRC_cpudev = tests/test-cpudev.c cpudev-linux.c
UNIT_SRC_vendor = tests/test-vendor.c vendor.c
UNIT_SRC_mhz = tests/test-mhz.c

# unit_test(name, build directory, extra flags)
define unit_test
$(2)/test-$(1): $$(UNIT_SRC_$(1)) $$(X86INFO_HEADERS) $$(BUILD_FLAGS)
	@mkdir -p $(2)
	$$(QUIET_CC)$$(CC) $$(CFLAGS) $(3) -o $$@ $$(UNIT_SRC_$(1))
endef

$(foreach t,$(UNIT_TESTS),$(eval $(call unit_test,$(t),tests/build,)))
$(foreach t,$(UNIT_TESTS),$(eval $(call unit_test,$(t),tests/build-asan,$(SAN_FLAGS))))

# lsmsr against a fake CPU and MSR device. The sub-make generates the
# register table headers.
LSMSR_FAKE_SRC = tests/lsmsr-fake.c lsmsr/lsmsr-opts.c signature.c vendor.c

# lsmsr_fake(build directory, extra flags)
define lsmsr_fake
$(1)/lsmsr-fake: $$(LSMSR_FAKE_SRC) lsmsr/lsmsr.c $$(wildcard lsmsr/*.regs) \
		$$(wildcard lsmsr/*.h) $$(X86INFO_HEADERS) $$(BUILD_FLAGS) | lsmsr
	@mkdir -p $(1)
	$$(QUIET_CC)$$(CC) $$(CFLAGS) $(2) -o $$@ $$(LSMSR_FAKE_SRC)
endef

$(eval $(call lsmsr_fake,tests/build,))
$(eval $(call lsmsr_fake,tests/build-asan,$(SAN_FLAGS)))

# test-opts includes commandline.c, so rebuild it when that changes.
tests/build/test-opts tests/build-asan/test-opts: commandline.c
# X86INFO_HEADERS does not cover lsmsr's option header.
tests/build/test-lsmsr tests/build-asan/test-lsmsr: lsmsr/lsmsr-opts.h
# test-mhz includes MHz.c.
tests/build/test-mhz tests/build-asan/test-mhz: MHz.c

# Build x86info against the CPUID replay backend and diff its output with
# the goldens in tests/dumps.
check: $(CHECK_BIN) $(UNIT_TESTS:%=tests/build/test-%) tests/build/lsmsr-fake lsmsr
	@for t in $(UNIT_TESTS); do tests/build/test-$$t > /dev/null || exit 1; done
	@sh tests/test-runner.sh
	@sh tests/test-lsmsr-cpuid.sh tests/build/lsmsr-fake
	@sh tests/test-lsmsr-msr.sh tests/build/lsmsr-fake
	@sh tests/test-createheader.sh
	@sh tests/test-grouping.sh $(CHECK_BIN)
	@sh tests/test-hypervisor.sh $(CHECK_BIN)
	@sh tests/test-cpu-selection.sh $(CHECK_BIN)
	@sh tests/test-replay.sh $(CHECK_BIN)
	@tests/run-tests.sh $(CHECK_BIN)

# Record this machine's CPUID leaves, TSC rates, microcode, XCR0, and selected MSRs
# as tests/dumps/$(VENDOR)/$(NAME).dump. Check the replay build's output, then
# create the golden with UPDATE=1 tests/run-tests.sh $(CHECK_BIN).
RECORD_DUMP = tests/dumps/$(VENDOR)/$(NAME)
RECORD_OPTS ?=
record: x86info
	@test -n "$(VENDOR)" -a -n "$(NAME)" || { echo "usage: make record VENDOR=<vendor> NAME=<dump name>"; exit 1; }
	@test ! -e $(RECORD_DUMP).dump || { echo "$(RECORD_DUMP).dump exists"; exit 1; }
	@mkdir -p tests/dumps/$(VENDOR)
	@tmp=$$(mktemp "$(RECORD_DUMP).dump.XXXXXX") || exit 1; \
		trap 'rm -f "$$tmp"' EXIT; trap 'exit 1' HUP INT TERM; \
		./x86info --capture $(RECORD_OPTS) > "$$tmp" && \
		ln -T -- "$$tmp" "$(RECORD_DUMP).dump"
	@echo "recorded $(RECORD_DUMP).dump: $$(grep -c '^CPU #' $(RECORD_DUMP).dump) CPUs"

# The unit tests and goldens again, built with ASan and UBSan.
ASAN_BIN = tests/build-asan/x86info

# Replay objects live in a per-build directory so the plain and sanitizer
# builds never share objects built with different flags.
REPLAY_SRC = $(wildcard *.c) $(wildcard vendors/*/*.c)

# replay_bin(binary, object directory, extra flags)
define replay_bin
$(1): $$(REPLAY_SRC:%.c=$(2)/%.o)
	$$(QUIET_CC)$$(CC) $$(CFLAGS) -DCPUID_REPLAY $(3) $$(LDFLAGS) -o $$@ \
	    $$^ $$(LIBPCI)

$(2)/%.o: %.c $$(BUILD_FLAGS)
	@mkdir -p $$(@D)
	$$(QUIET_CC)$$(CC) $$(CFLAGS) -DCPUID_REPLAY $(3) -MMD -MP -MF $$(@:.o=.d) \
	    -o $$@ -c $$<

-include $$(REPLAY_SRC:%.c=$(2)/%.d)
endef

$(eval $(call replay_bin,$(CHECK_BIN),tests/build/obj,))
$(eval $(call replay_bin,$(ASAN_BIN),tests/build-asan/obj,$(SAN_FLAGS)))

# Optional integration sweep; uses software emulation and needs no guest OS.
QEMU ?= qemu-system-x86_64
check-qemu: $(CHECK_BIN) $(ASAN_BIN) tests/build/qemu-rom.bin
	@python3 tests/qemu/run.py --qemu $(QEMU)

tests/build/qemu-rom.elf: tests/qemu/boot.S tests/qemu/collect.c tests/qemu/rom.ld \
		include/cpuid_limits.h
	@mkdir -p tests/build
	$(QUIET_CC)$(CC) -m32 -march=i486 -Os -Wall -Wextra -ffreestanding \
	    -fno-pie -fno-stack-protector -nostdlib -no-pie \
	    -Wl,-m,elf_i386 -Wl,-T,tests/qemu/rom.ld -Wl,--build-id=none \
	    -o $@ tests/qemu/boot.S tests/qemu/collect.c

tests/build/qemu-rom.bin: tests/build/qemu-rom.elf
	objcopy -O binary $< $@

check-asan: $(ASAN_BIN) $(UNIT_TESTS:%=tests/build-asan/test-%) \
		tests/build-asan/lsmsr-fake
	@for t in $(UNIT_TESTS); do tests/build-asan/test-$$t > /dev/null || exit 1; done
	@sh tests/test-lsmsr-cpuid.sh tests/build-asan/lsmsr-fake
	@sh tests/test-lsmsr-msr.sh tests/build-asan/lsmsr-fake
	@sh tests/test-grouping.sh $(ASAN_BIN)
	@sh tests/test-hypervisor.sh $(ASAN_BIN)
	@sh tests/test-cpu-selection.sh $(ASAN_BIN)
	@sh tests/test-replay.sh $(ASAN_BIN)
	@tests/run-tests.sh $(ASAN_BIN)

lsmsr:
	$(Q)$(MAKE) --no-print-directory -C lsmsr

-include $(X86INFO_SRC:%.c=$(DEPDIR)/%.d)
df = $(DEPDIR)/$(*D)/$(*F)

%.o : %.c $(BUILD_FLAGS)
	@mkdir -p $(DEPDIR)/$(*D)
	$(QUIET_CC)$(CC) $(CFLAGS) -MMD -MP -MF $(df).d -o $@ -c $<

tarball:
	@git archive --format=tar --prefix=x86info-$(VERSION)/ HEAD > x86info-$(VERSION).tar
	@xz -9 x86info-$(VERSION).tar


clean:
	@find . -name "*.o" -exec rm {} \;
	@find . -name "*~" -exec rm {} \;
	@rm -f x86info $(X86INFO_OBJS:.o=.d)
	@$(MAKE) --no-print-directory -C lsmsr clean
	@rm -f core.*
	@rm -rf $(DEPDIR)/*
	@rm -f x86info-coverity.tar.xz
	@rm -rf cov-int
	@rm -rf tests/build tests/build-asan

sparse:
	@sparse $(X86INFO_SRC)

cscope:
	@cscope -Rb

scan:
	@scan-build --use-analyzer=/usr/bin/clang make

tags:   $(X86INFO_SRC)
	@ctags -R --exclude=tmp

coverity:
	@rm -rf cov-int x86info-coverity.tar.xz
	@cov-build --dir cov-int make
	@tar cJvf x86info-coverity.tar.xz cov-int

