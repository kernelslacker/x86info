/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Probes of the machine x86info is running on, as opposed to the CPUs it
 *  is describing. Replay builds supply their own versions.
 */

#ifndef CPUID_REPLAY

#include <stdio.h>
#include <signal.h>
#include <setjmp.h>
#include <unistd.h>
#include <x86info.h>

bool is_root(void)
{
	return getuid() == 0;
}

static sigjmp_buf out;

static void sigill(__attribute__((__unused__))int sig)
{
	siglongjmp(out, 1);
}

int host_longnop(void)
{
	volatile int died;
	struct sigaction sa, old;

	sa.sa_handler = sigill;
	sigemptyset(&sa.sa_mask);
	/* The handler leaves via siglongjmp, so SIGILL must not stay blocked. */
	sa.sa_flags = SA_NODEFER;
	sigaction(SIGILL, &sa, &old);

	died = sigsetjmp(out, 1);

	/* 0f 1f is the multi-byte nop, which pre-P6 CPUs reject with #UD. */
	if (!died)
		asm volatile(".byte 0x0f,0x1f,0x00 /* nopl (%rax) */");

	sigaction(SIGILL, &old, NULL);

	return !died;
}

int host_microcode_version(unsigned int cpu, unsigned long long *ver)
{
	char path[80];
	FILE *f;
	int ret;

	snprintf(path, sizeof(path),
		 "/sys/devices/system/cpu/cpu%u/microcode/version", cpu);
	f = fopen(path, "r");
	if (!f)
		return 0;
	ret = fscanf(f, "%llx", ver) == 1;
	fclose(f);
	return ret;
}

bool host_xcr0(const struct cpudata *cpu, unsigned long long *value)
{
	const unsigned int xsave = (1u << 26) | (1u << 27);
	unsigned int ecx, eax, edx;

	if (!cpu->cpuid_level || (cpu->flags_ecx & xsave) != xsave)
		return false;
	/* Check OSXSAVE locally after binding, before executing XGETBV. */
	if (native_cpuid(cpu->number, 1, NULL, NULL, &ecx, NULL) ||
	    (ecx & xsave) != xsave)
		return false;
	asm volatile("xgetbv" : "=a" (eax), "=d" (edx) : "c" (0));
	*value = ((unsigned long long)edx << 32) | eax;
	return true;
}

int host_can_measure(void)
{
	return 1;
}

unsigned int host_recorded_MHz(unsigned int cpu)
{
	(void)cpu;
	return 0;
}

#endif	/* !CPUID_REPLAY */
