/*
 * lsmsr built against a fake CPU and MSR device, so its error paths can be
 * tested without root.  It reports an AMD family 0x10 CPU whose MSRs all
 * read as zero, except as directed by the environment:
 *
 *   FAKE_BAD_MSR=<address>  reading that register fails
 *   FAKE_SHORT_MSR=<address>  reading that register returns too little
 *   FAKE_NO_AFFINITY=1      the CPU cannot be bound for CPUID
 *   FAKE_NO_DEVICE=1        there is no MSR device
 */
#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <x86info.h>

static bool selected(const char *name, off_t msr)
{
	const char *value = getenv(name);

	return value && strtoul(value, NULL, 0) == (unsigned long)msr;
}

static ssize_t fake_pread(int fd, void *buf, size_t len, off_t offset)
{
	(void)fd;
	if (selected("FAKE_BAD_MSR", offset)) {
		errno = EIO;
		return -1;
	}
	if (selected("FAKE_SHORT_MSR", offset)) {
		errno = 0;
		return len / 2;
	}
	memset(buf, 0, len);
	return len;
}

static int fake_open(const char *path, int flags)
{
	(void)path;
	if (getenv("FAKE_NO_DEVICE")) {
		errno = ENOENT;
		return -1;
	}
	return open("/dev/null", flags);
}

int HaveCPUID(void)
{
	return 1;
}

int cpuid(unsigned int cpu, unsigned long long idx, unsigned int *eax,
	  unsigned int *ebx, unsigned int *ecx, unsigned int *edx)
{
	unsigned int regs[4] = { 0, 0, 0, 0 };

	(void)cpu;
	if (getenv("FAKE_NO_AFFINITY")) {
		errno = EINVAL;
		return CPUID_AFFINITY_ERROR;
	}
	if (idx == 0) {
		memcpy(&regs[1], "Auth", 4);
		memcpy(&regs[3], "enti", 4);
		memcpy(&regs[2], "cAMD", 4);
	} else if (idx == 1) {
		regs[0] = 0x00100f00;
	}
	if (eax)
		*eax = regs[0];
	if (ebx)
		*ebx = regs[1];
	if (ecx)
		*ecx = regs[2];
	if (edx)
		*edx = regs[3];
	return CPUID_OK;
}

#define pread(...) fake_pread(__VA_ARGS__)
#define open(...) fake_open(__VA_ARGS__)
#include "../lsmsr/lsmsr.c"
