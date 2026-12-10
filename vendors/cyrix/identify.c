/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Cyrix specific information.
 */

#include <stdio.h>
#include <x86info.h>
#include "cyrix.h"

/* Decode TLB and cache info descriptors */
static void decode_cyrix_tlb(FILE *out, int x)
{
	switch (x & 0xff) {
	case 0:
		break;
	case 0x70:
		fprintf(out, "TLB: 32 entries 4-way associative 4KB pages\n");
		break;
	case 0x80:
		fprintf(out, "L1 Cache: 16KB 4-way associative 16 bytes/line\n");
		break;
	}
}

/* Cyrix-specific information */
void identify_cyrix(struct cpudata *cpu)
{
	unsigned int eax;
	const char *name = NULL;

	switch (tuple(cpu) & 0xff0) {
	case 0x450:
		name = "MediaGX";
		break;
	case 0x520:
		name = cpu->stepping == 4 ? "GXm" : "6x86";
		break;
	case 0x600:
		name = "6x86/MX";
		break;
	case 0x620:
		name = "MII";
		break;
	}

	if (!name && cpu->maxei >= 0x80000001) {
		cpuid(cpu->number, 0x80000001, &eax, NULL, NULL, NULL);
		switch ((eax >> 8) & 0xf) {
		case 4:
			name = "MediaGX";
			break;
		case 5:
			name = "6x86/GXm";
			break;
		case 6:
			name = "6x86/MX";
			break;
		}
	}
	add_to_cpuname(name ? name : "Unknown CPU");
}

void show_cyrix_cache(FILE *out, struct cpudata *cpu)
{
	unsigned int i, ntlb;
	unsigned int eax, ebx, ecx, edx;

	if (cpu->cpuid_level >= 2) {
		unsigned int regs[4];

		fprintf(out, "TLB & L1 Cache info\n");
		ntlb = 1;
		for (i = 0; i < ntlb; i++) {
			if (cpuid_leaf2(cpu->number, i, regs))
				break;
			eax = regs[0];
			edx = regs[3];
			if (i == 0)
				ntlb = eax & 0xff;
			decode_cyrix_tlb(out, eax >> 8);
			decode_cyrix_tlb(out, eax >> 16);
			decode_cyrix_tlb(out, eax >> 24);

			/* ebx and ecx are reserved */
			if ((edx & 0x80000000) == 0) {
				decode_cyrix_tlb(out, edx);
				decode_cyrix_tlb(out, edx >> 8);
				decode_cyrix_tlb(out, edx >> 16);
				decode_cyrix_tlb(out, edx >> 24);
			}
		}
	}

	if (cpu->maxei >= 0x80000005) {
		fprintf(out, "TLB & L1 Cache info from extended info\n");
		/* TLB and L1 Cache info */
		cpuid (cpu->number, 0x80000005, &eax, &ebx, &ecx, &edx);
		decode_cyrix_tlb(out, ebx >> 8);
		decode_cyrix_tlb(out, ebx >> 16);
		decode_cyrix_tlb(out, ebx >> 24);

		/* eax and edx are reserved */
		if ((ecx & 0x80000000) == 0) {
			decode_cyrix_tlb(out, ecx);
			decode_cyrix_tlb(out, ecx >> 8);
			decode_cyrix_tlb(out, ecx >> 16);
			decode_cyrix_tlb(out, ecx >> 24);
		}
	}
}
