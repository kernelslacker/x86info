/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  AMD TLB and cache information (CPUID 0x80000005/6/19/21/1D).
 */

#include <stdio.h>
#include <x86info.h>
#include <amd.h>

/* CPUID 0x80000001 EDX: 1GB pages. */
#define EXT_EDX_PAGE1GB	(1u << 26)

static const char *do_assoc(unsigned int assoc, char *buf, size_t size)
{
	switch (assoc & 0xff) {
	case 0x0:
		return "";
	case 0x1:
		return "Direct mapped.";
	case 0xff:
		return "Fully associative.";
	default:
		snprintf(buf, size, "%u-way associative.", assoc);
		return buf;
	}
}

/* L2/L3 associativity field to number of ways; 0 for the special values. */
static const unsigned char l2assoc_ways[16] = {
	[0x2] = 2, [0x4] = 4, [0x6] = 8, [0x8] = 16, [0xa] = 32,
	[0xb] = 48, [0xc] = 64, [0xd] = 96, [0xe] = 128,
};

static const char *do_l2assoc(unsigned int assoc, char *buf, size_t size)
{
	switch (assoc) {
	case 0x0:
		return "Disabled.";
	case 0x1:
		return "Direct mapped.";
	case 0xf:
		return "Fully associative.";
	case 0x9:
		return "See CPUID 0x8000001D.";
	}

	if (assoc < ARRAY_SIZE(l2assoc_ways) && l2assoc_ways[assoc]) {
		snprintf(buf, size, "%u-way associative.", l2assoc_ways[assoc]);
		return buf;
	}
	return "";
}

void print_legacy_tlb(FILE *out, const char *label, bool encoded_assoc,
		      unsigned int assoc, unsigned int entries)
{
	char buf[32];
	const char *text = encoded_assoc ? do_l2assoc(assoc, buf, sizeof(buf)) :
		do_assoc(assoc, buf, sizeof(buf));

	fprintf(out, "%-28s%s%s%u entries.\n", label, text, *text ? " " : "",
	       entries);
}

void print_legacy_cache(FILE *out, const char *label, unsigned int size_kb,
			bool encoded_assoc, unsigned int assoc,
			unsigned int lines_per_tag, unsigned int line_size)
{
	char buf[32], size[24];
	const char *text = encoded_assoc ? do_l2assoc(assoc, buf, sizeof(buf)) :
		do_assoc(assoc, buf, sizeof(buf));

	fprintf(out, "%s:\n\tSize: %s", label,
	       format_cache_size(size_kb, size, sizeof(size)));
	if (*text)
		fprintf(out, "\t%s", text);
	fprintf(out, "\n\tlines per tag=%u\tline size=%u bytes.\n",
	       lines_per_tag, line_size);
}

void legacy_l2_fields(const struct cpudata *cpu, unsigned int ecx,
		      unsigned int *kb, unsigned int *assoc)
{
	/* VIA C3 models 7 and 8 moved both fields. */
	bool c3 = cpu->vendor == VENDOR_CENTAUR && cpu->family == 6 &&
		  (cpu->model == 7 || cpu->model == 8);

	*kb = ecx >> (c3 ? 24 : 16);
	*assoc = (ecx >> (c3 ? 16 : 12)) & 0xf;
}

static void legacy_l3_fields(unsigned int edx, unsigned int *kb, unsigned int *assoc)
{
	*kb = (edx >> 18) * 512;
	*assoc = (edx >> 12) & 0xf;
}

/* AMD and Centaur share the legacy extended cache formats. */
unsigned int enum_legacy_extended_caches(const struct cpudata *cpu, struct cache_info *c,
				unsigned int max)
{
	struct cache_info caches[4] = { { 0 } };
	unsigned int ecx, edx, i, n = 0;


	if (cpu->maxei >= 0x80000005 &&
	    !cpuid(cpu->number, 0x80000005, NULL, NULL, &ecx, &edx)) {
		caches[0] = (struct cache_info){ .level = 1, .type = 1,
			.kb = ecx >> 24, .ways = (ecx >> 16) & 0xff, .line = ecx & 0xff };
		caches[1] = (struct cache_info){ .level = 1, .type = 2,
			.kb = edx >> 24, .ways = (edx >> 16) & 0xff, .line = edx & 0xff };
	}
	if (cpu->maxei >= 0x80000006 &&
	    !cpuid(cpu->number, 0x80000006, NULL, NULL, &ecx, &edx)) {
		unsigned int kb, assoc;

		legacy_l2_fields(cpu, ecx, &kb, &assoc);
		caches[2] = (struct cache_info){ .level = 2, .type = 3, .kb = kb,
			.ways = assoc == 1 ? 1 : l2assoc_ways[assoc], .line = ecx & 0xff };
		if (cpu->vendor == VENDOR_AMD && family(cpu) >= 0x10) {
			legacy_l3_fields(edx, &kb, &assoc);
			caches[3] = (struct cache_info){ .level = 3, .type = 3, .kb = kb,
				.ways = assoc == 1 ? 1 : l2assoc_ways[assoc], .line = edx & 0xff };
		}
	}
	for (i = 0; i < ARRAY_SIZE(caches) && n < max; i++) {
		if (!caches[i].kb)
			continue;
		if (caches[i].level == 1 && caches[i].ways == 0xff)
			caches[i].ways = 0;
		c[n++] = caches[i];
	}
	return n;
}

static void show_deterministic_caches(FILE *out, const struct cpudata *cpu)
{
	static const char * const types[] = { "", "data", "instruction", "unified" };
	struct cache_info caches[MAX_DETERMINISTIC_CACHES];
	unsigned int n = enum_caches(cpu, caches, ARRAY_SIZE(caches)), i;

	if (n == 0)
		return;
	fprintf(out, "Caches (CPUID 0x8000001D):\n");
	for (i = 0; i < n; i++) {
		const struct cache_info *c = &caches[i];
		const char *type = c->type < ARRAY_SIZE(types) ? types[c->type] : "unknown";
		char size[24];

		fprintf(out, "\tL%u %s: %s, %u-way, line size=%u bytes, shared by %u threads\n",
		       c->level, type, format_cache_size(c->kb, size, sizeof(size)),
		       c->ways, c->line, c->sharing);
	}
}

void decode_amd_cacheinfo(FILE *out, struct cpudata *cpu)
{
	unsigned int eax, ebx, ecx, edx;
	unsigned int tlb1g_eax = 0, tlb1g_ebx = 0;
	unsigned int shift = 0;
	int have_1g = 0;

	if ((cpu->eflags_edx & EXT_EDX_PAGE1GB) && cpu->maxei >= 0x80000019) {
		cpuid(cpu->number, 0x80000019, &tlb1g_eax, &tlb1g_ebx, NULL, NULL);
		have_1g = 1;

		print_legacy_tlb(out, "L1 Data TLB (1G):", true, tlb1g_eax >> 28,
			  (tlb1g_eax >> 16) & 0xfff);
		print_legacy_tlb(out, "L1 Instruction TLB (1G):", true,
			  (tlb1g_eax >> 12) & 0xf, tlb1g_eax & 0xfff);
	}

	if (cpu->maxei >= 0x80000005) {
		/* TLB and cache info */
		cpuid(cpu->number, 0x80000005, &eax, &ebx, &ecx, &edx);

		print_legacy_tlb(out, "L1 Data TLB (2M/4M):", false, eax >> 24,
			  (eax >> 16) & 0xff);
		print_legacy_tlb(out, "L1 Instruction TLB (2M/4M):", false,
			  (eax >> 8) & 0xff, eax & 0xff);
		print_legacy_tlb(out, "L1 Data TLB (4K):", false, ebx >> 24,
			  (ebx >> 16) & 0xff);
		print_legacy_tlb(out, "L1 Instruction TLB (4K):", false,
			  (ebx >> 8) & 0xff, ebx & 0xff);

		print_legacy_cache(out, "L1 Data cache", ecx >> 24, false,
			    (ecx >> 16) & 0xff, (ecx >> 8) & 0xff, ecx & 0xff);
		print_legacy_cache(out, "L1 Instruction cache", edx >> 24, false,
			    (edx >> 16) & 0xff, (edx >> 8) & 0xff, edx & 0xff);
	}

	if (have_1g) {
		print_legacy_tlb(out, "L2 Data TLB (1G):", true, tlb1g_ebx >> 28,
			  (tlb1g_ebx >> 16) & 0xfff);
		print_legacy_tlb(out, "L2 Instruction TLB (1G):", true,
			  (tlb1g_ebx >> 12) & 0xf, tlb1g_ebx & 0xfff);
	}

	if (cpu->maxei >= 0x80000006) {
		unsigned int kb, assoc;

		/* K6-III (and later) on-chip L2 cache size */
		cpuid(cpu->number, 0x80000006, &eax, &ebx, &ecx, &edx);

		/* L2TlbSizeX32: L2 TLB sizes are multiples of 32 */
		if (cpu->maxei >= 0x80000021) {
			unsigned int ext2_eax;

			cpuid(cpu->number, 0x80000021, &ext2_eax, NULL, NULL, NULL);
			if (ext2_eax & (1 << 14))
				shift = 5;
		}

		print_legacy_tlb(out, "L2 Data TLB (2M/4M):", true, eax >> 28,
			  ((eax >> 16) & 0xfff) << shift);
		print_legacy_tlb(out, "L2 Instruction TLB (2M/4M):", true,
			  (eax >> 12) & 0xf, (eax & 0xfff) << shift);
		print_legacy_tlb(out, "L2 Data TLB (4K):", true, ebx >> 28,
			  ((ebx >> 16) & 0xfff) << shift);
		print_legacy_tlb(out, "L2 Instruction TLB (4K):", true,
			  (ebx >> 12) & 0xf, (ebx & 0xfff) << shift);

		legacy_l2_fields(cpu, ecx, &kb, &assoc);
		print_legacy_cache(out, "L2 cache", kb, true, assoc,
			    (ecx >> 8) & 0x0f, ecx & 0xff);
		if (family(cpu) >= 0x10) {
			legacy_l3_fields(edx, &kb, &assoc);
			if (!kb)
				fprintf(out, "L3 (shared) cache:\n\tnone/disabled\n");
			else
				print_legacy_cache(out, "L3 (shared) cache", kb, true, assoc,
					    (edx >> 8) & 0x0f, edx & 0xff);
		}
	}

	show_deterministic_caches(out, cpu);

	fprintf(out, "\n");
}
