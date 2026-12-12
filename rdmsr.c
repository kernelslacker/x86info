/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Generic routines for reading MSRs.
 */

#include <stdio.h>
#include <x86info.h>

/* Print a value in binary, preceded by the address and hex value if labelled. */
void print_msr(unsigned int msr, unsigned long long val, int size,
		      bool labelled)
{
	if (size == 32) {
		if (labelled)
			printf("MSR: 0x%08x=0x%08x : ", msr, (unsigned int)val);
		binary32((uint32_t)val);
	}
	if (size == 64) {
		if (labelled)
			printf("MSR: 0x%08x=0x%016llx : ", msr, val);
		binary64(val);
	}
}

/*
 * Read and print an MSR, returning the value printed so that any decoding
 * agrees with it.
 */
bool dumpmsr(unsigned int cpu, unsigned int msr, int size, bool labelled,
	     unsigned long long *val)
{
	unsigned long long local;

	if (!val)
		val = &local;
	if (!read_msr(cpu, msr, val)) {
		printf("Couldn't read MSR 0x%x\n", msr);
		return false;
	}
	print_msr(msr, *val, size, labelled);
	return true;
}
