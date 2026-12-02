/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Get CPU name string from cpuid.
 */

#include <stdio.h>
#include <string.h>
#include <x86info.h>
#include <amd.h>

void get_brand_string(struct cpudata *cpu)
{
	unsigned int i, j;
	unsigned int eax, ebx, ecx, edx;
	char *namestring = cpu->brand_string, *cp;
	size_t len;

	if (cpu->maxei < 0x80000004)
		return;

	cp = namestring;
	for (j = 0x80000002; j <= 0x80000004; j++) {
		cpuid(cpu->number, j, &eax, &ebx, &ecx, &edx);

		for (i = 0; i < 4; i++)
			*cp++ = eax >> (8 * i);
		for (i = 0; i < 4; i++)
			*cp++ = ebx >> (8 * i);
		for (i = 0; i < 4; i++)
			*cp++ = ecx >> (8 * i);
		for (i = 0; i < 4; i++)
			*cp++ = edx >> (8 * i);
	}
	*cp = '\0';
	cp = namestring;
	while (*cp == ' ')
		cp++;

	/* Broken BIOS? Try to determine the model name ourselves.  */
	if (strstr(cp, "unknown") != NULL) {
		if (cpu->vendor == VENDOR_AMD && cpu->cpuid_level >= 1 && cpu->maxei >= 0x80000001) {
			cp = namestring;
			fix_amd_model_name(cpu, cp, sizeof(cpu->brand_string));
		}
	}

	len = strlen(cp);
	while (len > 0 && cp[len - 1] == ' ')
		cp[--len] = '\0';

	memmove(namestring, cp, len + 1);
}

void display_model_name(const struct cpudata *cpu)
{
	if (cpu->brand_string[0])
		printf("Processor name string (BIOS programmed): %s\n", cpu->brand_string);
}
