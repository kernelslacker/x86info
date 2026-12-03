/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Vendor identification from the CPUID leaf 0 vendor string.
 */

#include <string.h>
#include <x86info.h>

enum vendor vendor_from_cpuid(unsigned int ebx, unsigned int edx, unsigned int ecx)
{
	static const struct {
		char id[12];
		enum vendor vendor;
	} vendors[] = {
		{ "GenuineIntel", VENDOR_INTEL },
		{ "GenuineTMx86", VENDOR_TRANSMETA },
		{ "TransmetaCPU", VENDOR_TRANSMETA },
		{ "AuthenticAMD", VENDOR_AMD },
		{ "HygonGenuine", VENDOR_AMD },
		{ "CyrixInstead", VENDOR_CYRIX },
		{ "CentaurHauls", VENDOR_CENTAUR },
		{ "  Shanghai  ", VENDOR_CENTAUR },
		{ "Geode by NSC", VENDOR_NATSEMI },
		{ "RiseRiseRise", VENDOR_RISE },
		{ "SiS SiS SiS ", VENDOR_SIS },
	};
	const unsigned int id[] = { ebx, edx, ecx };
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(vendors); i++)
		if (!memcmp(vendors[i].id, id, sizeof(id)))
			return vendors[i].vendor;

	return VENDOR_UNKNOWN;
}
