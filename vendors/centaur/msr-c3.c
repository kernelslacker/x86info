/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Centaur specific parts.
 */
#include <stdio.h>
#include <x86info.h>
#include "centaur.h"

void dump_C3_MSR (struct cpudata *cpu)
{
	if (cpu->emodel != 0)
		return;

	printf("FCR: ");
	dumpmsr(cpu->number, 0x1107, 32, true, NULL);

	if (cpu->model==6 || cpu->model==7) {
		printf("Power management: Longhaul\n");
		decode_c3_power(cpu, C3_LONGHAUL);
	}

	if (cpu->model==8 || cpu->model==9) {
		printf("Power management: Powersaver\n");
		decode_c3_power(cpu, C3_POWERSAVER);
	}
}
