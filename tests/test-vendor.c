/*
 * Check the vendor string to vendor mapping.
 */
#include <stdio.h>
#include <string.h>
#include <x86info.h>

static int fail;

/* Map a 12-byte vendor string the way CPUID leaf 0 returns it (EBX, EDX, ECX). */
static void check(const char *str, enum vendor want)
{
	unsigned int ebx, edx, ecx;
	enum vendor got;

	memcpy(&ebx, str, 4);
	memcpy(&edx, str + 4, 4);
	memcpy(&ecx, str + 8, 4);
	got = vendor_from_cpuid(ebx, edx, ecx);
	if (got != want) {
		fprintf(stderr, "\"%s\": got vendor %d, want %d\n", str, got, want);
		fail = 1;
	}
}

int main(void)
{
	check("GenuineIntel", VENDOR_INTEL);
	check("GenuineTMx86", VENDOR_TRANSMETA);
	check("TransmetaCPU", VENDOR_TRANSMETA);
	check("AuthenticAMD", VENDOR_AMD);
	check("HygonGenuine", VENDOR_AMD);
	check("CyrixInstead", VENDOR_CYRIX);
	check("CentaurHauls", VENDOR_CENTAUR);
	check("  Shanghai  ", VENDOR_CENTAUR);
	check("Geode by NSC", VENDOR_NATSEMI);
	check("RiseRiseRise", VENDOR_RISE);
	check("SiS SiS SiS ", VENDOR_SIS);
	check("FakeVendCpu!", VENDOR_UNKNOWN);
	check("GenuineIntex", VENDOR_UNKNOWN);
	check("GenuineTMx87", VENDOR_UNKNOWN);
	check("AuthenticXYZ", VENDOR_UNKNOWN);
	/* The retired byte-swapped Rise word must not match. */
	check("esiRRiseRise", VENDOR_UNKNOWN);

	return fail;
}
