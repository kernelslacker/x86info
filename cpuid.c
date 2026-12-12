/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Generic routines for retrieving cpuid registers.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <x86info.h>

/* Store regs[0..3] into the registers the caller wants, skipping NULLs. */
void cpuid_store(unsigned int *eax, unsigned int *ebx, unsigned int *ecx,
		 unsigned int *edx, const unsigned int regs[4])
{
	if (eax != NULL)
		*eax = regs[0];
	if (ebx != NULL)
		*ebx = regs[1];
	if (ecx != NULL)
		*ecx = regs[2];
	if (edx != NULL)
		*edx = regs[3];
}

int native_cpuid(unsigned int cpunr, unsigned long long idx,
	unsigned int *eax, unsigned int *ebx,
	unsigned int *ecx, unsigned int *edx)
{
	unsigned int regs[4] = { 0, 0, idx >> 32, 0 };

	if (bind_cpu(cpunr)) {
		regs[2] = 0;
		cpuid_store(eax, ebx, ecx, edx, regs);
		return CPUID_AFFINITY_ERROR;
	}

	asm("cpuid"
		: "=a" (regs[0]),
		  "=b" (regs[1]),
		  "+c" (regs[2]),
		  "=d" (regs[3])
		: "0" ((unsigned int)idx));

	cpuid_store(eax, ebx, ecx, edx, regs);
	return 0;
}

/* Some CPUID calls want 'count' to be placed in ecx */
int cpuid_count(unsigned int CPU_number, unsigned int op, int count,
	unsigned int *eax, unsigned int *ebx,
	unsigned int *ecx, unsigned int *edx)
{
	return cpuid(CPU_number, op | ((unsigned long long)(unsigned int)count << 32),
	      eax, ebx, ecx, edx);
}


/* Leaf 2 records use the dump's subleaf field as a response index. */
int cpuid_leaf2(unsigned int cpu, unsigned int iteration, unsigned int regs[4])
{
#ifndef CPUID_REPLAY
	iteration = 0;
#endif
	return cpuid_count(cpu, 2, iteration, &regs[0], &regs[1], &regs[2], &regs[3]);
}

/* Largest plausible leaf in the range starting at base, or 0 if bogus. */
unsigned int sane_max_leaf(unsigned int max, unsigned int base)
{
	if ((max & 0xffff0000) != base)
		return 0;
	if (max - base > 0xff)
		return base + 0xff;
	return max;
}

enum subleaf_state {
	SUBLEAF_END,
	SUBLEAF_SHOW,
	SUBLEAF_SKIP,
};

/* With r == NULL, check only the rules that can be applied before a read. */
static enum subleaf_state subleaf_state(unsigned int leaf, unsigned int sub,
					const unsigned int r[4],
					const unsigned int r0[4])
{
	switch (leaf) {
	case 4:
	case 0x8000001d:
		return (!r || (r[0] & 0x1f)) ? SUBLEAF_SHOW : SUBLEAF_END;
	case 7:
	case 0x14:
	case 0x17:
	case 0x1d:
	case 0x20:
	case 0x24:
		return sub <= r0[0] ? SUBLEAF_SHOW : SUBLEAF_END;
	case 0x18:
		return sub <= r0[0] && sub < 64 ? SUBLEAF_SHOW : SUBLEAF_END;
	case 0xb:
	case 0x1f:
	case 0x80000026:
		return (!r || ((r[2] >> 8) & 0xff)) ? SUBLEAF_SHOW : SUBLEAF_END;
	case 0xd:
		if (sub >= 32)
			return SUBLEAF_END;
		return !r || sub < 2 || r[0] || r[1] || r[2] || r[3] ?
			SUBLEAF_SHOW : SUBLEAF_SKIP;
	case 0x1b:
		return !r || (r[0] & 0xfff) ? SUBLEAF_SHOW : SUBLEAF_END;
	case 0x12:
		if (sub >= 32)
			return SUBLEAF_END;
		return !r || sub < 2 || (r[0] & 0xf) ? SUBLEAF_SHOW : SUBLEAF_END;
	case 0xf:
		if (sub >= 32)
			return SUBLEAF_END;
		return (r0[3] >> sub) & 1 ? SUBLEAF_SHOW : SUBLEAF_SKIP;
	case 0x10:
	case 0x80000020:
		if (sub >= 32)
			return SUBLEAF_END;
		return (r0[1] >> sub) & 1 ? SUBLEAF_SHOW : SUBLEAF_SKIP;
	case 0x23:
		if (sub >= 32)
			return SUBLEAF_END;
		return (r0[0] >> sub) & 1 ? SUBLEAF_SHOW : SUBLEAF_SKIP;
	default:
		return SUBLEAF_END;
	}
}

static void report_cpuid_failure(unsigned int cpunum, unsigned int leaf)
{
	fprintf(stderr, "CPU #%u: CPUID leaf 0x%08x read failed: %s; raw dump stopped.\n",
		cpunum, leaf, strerror(errno));
}

/* Dump subleaves 1 and up of the leaves that have them; -1 if a read fails. */
static int dump_subleaves(unsigned int cpunum, unsigned int leaf,
			   const unsigned int r0[4])
{
	unsigned int sub;
	unsigned int r[4];

	for (sub = 1; sub < 64; sub++) {
		enum subleaf_state state = subleaf_state(leaf, sub, NULL, r0);

		if (state == SUBLEAF_END)
			break;
		if (state == SUBLEAF_SKIP)
			continue;
		if (cpuid_count(cpunum, leaf, sub, &r[0], &r[1], &r[2], &r[3])) {
			report_cpuid_failure(cpunum, leaf);
			return -1;
		}
		switch (subleaf_state(leaf, sub, r, r0)) {
		case SUBLEAF_END:
			return 0;
		case SUBLEAF_SKIP:
			continue;
		case SUBLEAF_SHOW:
			break;
		}
		printf("eax in: 0x%08x, ecx in: 0x%x, eax = %08x ebx = %08x ecx = %08x edx = %08x\n",
		       leaf, sub, r[0], r[1], r[2], r[3]);
	}
	return 0;
}

int dump_raw_cpuid(const struct cpudata *cpu, unsigned int begin, unsigned int end)
{
	unsigned int i, cpunum = cpu->number;
	unsigned int eax, ebx, ecx, edx;
	unsigned int r0[4];

	/* Dump all the CPUID results in raw hex */
	if (end < begin)
		return 0;

	for (i = begin; ; i++) {
		if (cpuid(cpunum, i, &eax, &ebx, &ecx, &edx)) {
			report_cpuid_failure(cpunum, i);
			return -1;
		}
		printf("eax in: 0x%08x, eax = %08x ebx = %08x ecx = %08x edx = %08x\n", i, eax, ebx, ecx, edx);
		r0[0] = eax;
		r0[1] = ebx;
		r0[2] = ecx;
		r0[3] = edx;
		if (i == 2 && (cpu->vendor == VENDOR_INTEL || cpu->vendor == VENDOR_CYRIX)) {
			unsigned int sub;

			for (sub = 1; sub < (eax & 0xff); sub++) {
				unsigned int regs[4];

				if (cpuid_leaf2(cpunum, sub, regs)) {
					report_cpuid_failure(cpunum, i);
					return -1;
				}
				printf("eax in: 0x%08x, ecx in: 0x%x, eax = %08x ebx = %08x ecx = %08x edx = %08x\n",
				       i, sub, regs[0], regs[1], regs[2], regs[3]);
			}
		}
		if (dump_subleaves(cpunum, i, r0))
			return -1;
		if (i == end)
			break;
	}
	printf("\n");
	return 0;
}
