/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <x86info.h>

enum isa_register {
	LEAF1_EDX,
	LEAF1_ECX,
	EXT1_EDX,
	EXT1_ECX,
	LEAF7_EBX,
	XCR0,
};

/* Cumulative requirements from the x86-64 psABI, table 3.1. */
static const struct {
	unsigned int level;
	enum isa_register reg;
	unsigned int bit;
	const char *name;
} requirements[] = {
	{ 1, EXT1_EDX, 29, "long mode" },
	{ 1, LEAF1_EDX, 0, "FPU" },
	{ 1, LEAF1_EDX, 8, "CMPXCHG8B" },
	{ 1, LEAF1_EDX, 15, "CMOV" },
	{ 1, LEAF1_EDX, 23, "MMX" },
	{ 1, LEAF1_EDX, 24, "FXSR" },
	{ 1, LEAF1_EDX, 25, "SSE" },
	{ 1, LEAF1_EDX, 26, "SSE2" },
	{ 2, LEAF1_ECX, 0, "SSE3" },
	{ 2, LEAF1_ECX, 9, "SSSE3" },
	{ 2, LEAF1_ECX, 13, "CMPXCHG16B" },
	{ 2, LEAF1_ECX, 19, "SSE4.1" },
	{ 2, LEAF1_ECX, 20, "SSE4.2" },
	{ 2, LEAF1_ECX, 23, "POPCNT" },
	{ 2, EXT1_ECX, 0, "LAHF/SAHF in 64-bit mode" },
	{ 3, LEAF1_ECX, 28, "AVX" },
	{ 3, LEAF7_EBX, 5, "AVX2" },
	{ 3, LEAF7_EBX, 3, "BMI1" },
	{ 3, LEAF7_EBX, 8, "BMI2" },
	{ 3, LEAF1_ECX, 29, "F16C" },
	{ 3, LEAF1_ECX, 12, "FMA" },
	{ 3, EXT1_ECX, 5, "LZCNT" },
	{ 3, LEAF1_ECX, 22, "MOVBE" },
	{ 3, LEAF1_ECX, 26, "XSAVE" },
	{ 3, LEAF1_ECX, 27, "OSXSAVE" },
	{ 3, XCR0, 1, "XCR0 XMM state" },
	{ 3, XCR0, 2, "XCR0 YMM state" },
	{ 4, LEAF7_EBX, 16, "AVX512F" },
	{ 4, LEAF7_EBX, 17, "AVX512DQ" },
	{ 4, LEAF7_EBX, 28, "AVX512CD" },
	{ 4, LEAF7_EBX, 30, "AVX512BW" },
	{ 4, LEAF7_EBX, 31, "AVX512VL" },
	{ 4, XCR0, 5, "XCR0 opmask state" },
	{ 4, XCR0, 6, "XCR0 upper ZMM state" },
	{ 4, XCR0, 7, "XCR0 high ZMM register state" },
};

struct isa_level get_isa_level(const struct cpudata *cpu)
{
	unsigned int regs[] = {
		[LEAF1_EDX] = cpu->cpuid_level ? cpu->flags_edx : 0,
		[LEAF1_ECX] = cpu->cpuid_level ? cpu->flags_ecx : 0,
		[EXT1_EDX] = cpu->eflags_edx,
		[EXT1_ECX] = cpu->eflags_ecx,
		[LEAF7_EBX] = 0,
		[XCR0] = 0,
	};
	bool have_leaf7 = cpu->cpuid_level < 7 ||
		!cpuid_count(cpu->number, 7, 0, NULL, &regs[LEAF7_EBX], NULL, NULL);
	enum xcr0_status status = XCR0_NOT_NEEDED;
	size_t i;

	/*
	 * 64-bit Linux enables OSFXSR and SYSCALL (EFER.SCE). The CPUID
	 * SYSCALL flag can be clear in legacy mode on Intel.
	 */
	for (i = 0; i < ARRAY_SIZE(requirements); i++) {
		enum isa_register reg = requirements[i].reg;
		unsigned int verified = requirements[i].level - 1;

		if (reg == LEAF7_EBX && !have_leaf7)
			return (struct isa_level){ verified, "CPUID leaf 7 unavailable", status };
		if (reg == XCR0 && status != XCR0_READ) {
			unsigned long long xcr0;

			if (!host_xcr0(cpu, &xcr0))
				return (struct isa_level){ verified, "XCR0 unavailable",
							   XCR0_UNREADABLE };
			regs[XCR0] = (unsigned int)xcr0;
			status = XCR0_READ;
		}
		if (!(regs[reg] & (1u << requirements[i].bit)))
			return (struct isa_level){ verified, requirements[i].name, status };
	}
	return (struct isa_level){ 4, NULL, status };
}

const char *isa_level_name(unsigned int level)
{
	static const char *const names[] = {
		NULL, "x86-64", "x86-64-v2", "x86-64-v3", "x86-64-v4",
	};

	return names[level];
}

/* One pass over the CPUs, so that a report need not repeat it for each. */
bool isa_have_xcr0(const struct cpudata *cpus, unsigned int n)
{
	unsigned int i;

	for (i = 0; i < n; i++)
		if (cpus[i].isa.xcr0 == XCR0_READ)
			return true;
	return false;
}

/*
 * CPUs share one feature set, so a failed XCR0 read (e.g. a CPU outside our
 * cpuset) says nothing if another CPU could be read.
 */
bool isa_skipped(const struct cpudata *cpu, bool have_xcr0)
{
	return have_xcr0 && cpu->isa.xcr0 == XCR0_UNREADABLE;
}

const struct cpudata *isa_limiting_cpu(const struct cpudata *cpus, unsigned int n,
				       bool have_xcr0)
{
	const struct cpudata *limiting = NULL;
	unsigned int i;

	for (i = 0; i < n; i++)
		if (!isa_skipped(&cpus[i], have_xcr0) &&
		    (!limiting || cpus[i].isa.level < limiting->isa.level))
			limiting = &cpus[i];
	return limiting;
}

void show_isa_level(const struct cpudata *cpus, unsigned int n, bool partial)
{
	bool have_xcr0 = isa_have_xcr0(cpus, n);
	const struct cpudata *cpu = isa_limiting_cpu(cpus, n, have_xcr0);
	const char *level = isa_level_name(cpu->isa.level);
	unsigned int i;

	printf("Highest verified ISA level%s: %s\n",
	       partial ? " (queried CPUs only)" : "", level ? level : "none");
	if (cpu->isa.blocker)
		printf("CPU #%u blocks %s: %s\n", cpu->number,
		       isa_level_name(cpu->isa.level + 1), cpu->isa.blocker);
	for (i = 0; i < n; i++)
		if (isa_skipped(&cpus[i], have_xcr0))
			printf("CPU #%u skipped: XCR0 unavailable\n", cpus[i].number);
}
