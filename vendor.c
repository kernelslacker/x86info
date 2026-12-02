/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Vendor identification from the CPUID leaf 0 vendor string.
 */

#include <x86info.h>

/* The first four characters of a vendor string, as EBX holds them. */
#define VENDOR_WORD(a, b, c, d) \
	((unsigned int)(a) | (unsigned int)(b) << 8 | \
	 (unsigned int)(c) << 16 | (unsigned int)(d) << 24)

/* Map the CPUID leaf 0 vendor string registers to a vendor. */
enum vendor vendor_from_cpuid(unsigned int ebx, unsigned int edx)
{
	switch (ebx) {
	case VENDOR_WORD('G', 'e', 'n', 'u'):
		/* "GenuineTMx86" shares "Genu" with "GenuineIntel"; EDX is "ineT" */
		if (edx == VENDOR_WORD('i', 'n', 'e', 'T'))
			return VENDOR_TRANSMETA;
		return VENDOR_INTEL;
	case VENDOR_WORD('T', 'r', 'a', 'n'):	/* "TransmetaCPU" */
		return VENDOR_TRANSMETA;
	case VENDOR_WORD('H', 'y', 'g', 'o'):	/* "HygonGenuine" */
	case VENDOR_WORD('A', 'u', 't', 'h'):	/* "AuthenticAMD" */
		return VENDOR_AMD;
	case VENDOR_WORD('C', 'y', 'r', 'i'):	/* "CyrixInstead" */
		return VENDOR_CYRIX;
	case VENDOR_WORD('C', 'e', 'n', 't'):	/* "CentaurHauls" */
	case VENDOR_WORD(' ', ' ', 'S', 'h'):	/* "  Shanghai  " (Zhaoxin) */
		return VENDOR_CENTAUR;
	case VENDOR_WORD('G', 'e', 'o', 'd'):	/* "Geode by NSC" */
		return VENDOR_NATSEMI;
	case VENDOR_WORD('R', 'i', 's', 'e'):	/* "RiseRiseRise" */
		return VENDOR_RISE;
	case VENDOR_WORD('S', 'i', 'S', ' '):	/* "SiS SiS SiS " */
		return VENDOR_SIS;
	default:
		return VENDOR_UNKNOWN;
	}
}
