/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Microcode revision from sysfs; AMD falls back to MSR 0x8b as root.
 */

#include <stdio.h>
#include <x86info.h>
#include <intel.h>

void get_microcode(struct cpudata *cpu)
{
	unsigned long long ver;

	if (cpu->vendor != VENDOR_INTEL && cpu->vendor != VENDOR_AMD)
		return;
	if ((cpu->vendor == VENDOR_INTEL && cpu->family < 6) ||
	    (cpu->vendor == VENDOR_AMD && family(cpu) < 0xf))
		return;

	if (host_microcode_version(cpu->number, &ver) ||
	    (cpu->vendor == VENDOR_AMD && is_root() &&
	     read_msr(cpu->number, MSR_IA32_UCODE_REV, &ver)))
		cpu->microcode = ver;
}

void display_microcode(const struct cpudata *cpu)
{
	if (cpu->microcode)
		printf("Microcode version: 0x%llx\n\n", cpu->microcode);
}
