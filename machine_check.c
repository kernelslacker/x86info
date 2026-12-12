/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Machine check bank dump shared by the vendors.
 */

#include <stdio.h>
#include <x86info.h>
#include <machine_check.h>

#define MAX_LEGACY_MC_BANKS 32
#define MAX_SMCA_BANKS 64
#define SMCA_MC0_CTL 0xc0002000u

void dump_mc_banks(unsigned int cpunum, unsigned int banks, bool smca)
{
	unsigned int limit = smca ? MAX_SMCA_BANKS : MAX_LEGACY_MC_BANKS;
	unsigned int base = smca ? SMCA_MC0_CTL : MC_CTL;
	unsigned int stride = smca ? 0x10 : 4;
	unsigned int i;

	if (banks > limit) {
		printf("CPU reports %u banks; displaying the first %u.\n", banks, limit);
		banks = limit;
	}
	for (i = 0; i < banks; i++) {
		unsigned int ctl = base + i * stride;

		printf("Bank: %u (0x%x)\n", i, ctl);
		printf("MC%uCTL:    ", i);
		dumpmsr(cpunum, ctl, 64, false, NULL);
		printf("MC%uSTATUS: ", i);
		dumpmsr(cpunum, ctl + (MC_STATUS - MC_CTL), 64, false, NULL);
		printf("MC%uADDR:   ", i);
		dumpmsr(cpunum, ctl + (MC_ADDR - MC_CTL), 64, false, NULL);
		printf("MC%uMISC:   ", i);
		dumpmsr(cpunum, ctl + (MC_MISC - MC_CTL), 64, false, NULL);
		printf("\n");
	}
}
