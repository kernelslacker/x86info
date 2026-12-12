/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  AMD-specific errata information
 */

#include <stdio.h>
#include <x86info.h>
#include "amd.h"

static void show_k7_bugs(struct cpudata *cpu, const char *label)
{
	unsigned long long val;

	/* As per 27212 0.2 - Some newer athlons are more robust with
	   CLK_CTL reprogrammed to 0x20000000 instead of 0x60000000 */
	if (is_root() && tuple(cpu) >= 0x681) {
		if (read_msr (cpu->number, MSR_CLKCTL, &val)) {
			if ((val & 0xfff00000) != 0x20000000) {
				printf("%sCLK_CTL is programmed to %08llx, instead of %08llx\n",
						label, val, (val & ~0xfff00000ULL) | 0x20000000);
			}
		}
	}
}

static void show_amd_bugs(struct cpudata *cpu, const char *label)
{
	switch (cpu->family) {
	/* Athlons. */
	case 6:
		show_k7_bugs(cpu, label);
		break;

	default:
		break;
	}
}

/* Diagnostics read from this CPU's MSRs; labelled when apart from its report. */
void show_amd_msr_diagnostics(struct cpudata *cpu, bool labelled)
{
	char label[24] = "";

	if (labelled)
		snprintf(label, sizeof(label), "CPU #%u: ", cpu->number);

	if (want_powernow() && has_powernow_msrs(cpu)) {
		if (labelled)
			printf("CPU #%u:\n", cpu->number);
		decode_powernow_msrs(cpu);
	}

	if (opts.show_bugs)
		show_amd_bugs(cpu, label);
}
