/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <stdio.h>
#include <x86info.h>
#include "intel.h"

void dump_performance_msrs(struct cpudata *cpu)
{
	unsigned long long perf_status, misc_enable;
	bool have_perf = read_msr(cpu->number, MSR_IA32_PERF_STATUS, &perf_status);
	bool have_misc = read_msr(cpu->number, MSR_IA32_MISC_ENABLE, &misc_enable);

	if (!have_perf && !have_misc)
		return;
	printf("Performance msrs:\n");
	if (have_perf)
		printf("  MSR_IA32_PERF_STATUS: 0x%llx\n", perf_status);

	if (have_misc) {
		printf("  MSR_IA32_MISC_ENABLE: 0x%llx", misc_enable);
		decode_misc_enable_brief(misc_enable);
	}
	printf("\n");
}
