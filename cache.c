/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Cache size formatting shared by the vendors.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <x86info.h>
#include <amd.h>
#include <intel.h>

/* "32KB", or "2MB" when the size is a whole number of megabytes. */
const char *format_cache_size(unsigned long long kb, char *buf, size_t len)
{
	if (kb >= 1024 && kb % 1024 == 0)
		snprintf(buf, len, "%lluMB", kb / 1024);
	else
		snprintf(buf, len, "%lluKB", kb);
	return buf;
}

/* Cache leaf for the vendor, or 0 if none enumerates caches. */
static unsigned int cache_leaf(const struct cpudata *cpu)
{
	if ((cpu->vendor == VENDOR_INTEL || cpu->vendor == VENDOR_CENTAUR) &&
	    cpu->cpuid_level >= 4)
		return 4;
	/* Guests can expose the cache leaf with TOPOEXT masked. */
	if (cpu->vendor == VENDOR_AMD && cpu->maxei >= 0x8000001d &&
	    (family(cpu) >= 0x17 || (cpu->eflags_ecx & AMD_ECX_TOPOEXT)))
		return 0x8000001d;
	return 0;
}

/* Fill c[] from leaf 4 / 0x8000001D; returns the number of caches. */
unsigned int enum_caches(const struct cpudata *cpu, struct cache_info *c,
			 unsigned int max)
{
	unsigned int leaf = cache_leaf(cpu), n = 0, sub;

	if (!leaf)
		return 0;
	for (sub = 0; sub < max; sub++) {
		unsigned int eax, ebx, ecx, edx;

		cpuid_count(cpu->number, leaf, sub, &eax, &ebx, &ecx, &edx);
		if ((eax & 0x1f) == 0)
			break;
		c[n].type = eax & 0x1f;
		c[n].level = (eax >> 5) & 7;
		c[n].sharing = ((eax >> 14) & 0xfff) + 1;
		c[n].ways = ((ebx >> 22) & 0x3ff) + 1;
		c[n].line = (ebx & 0xfff) + 1;
		c[n].kb = (unsigned long long)c[n].ways *
			  (((ebx >> 12) & 0x3ff) + 1) * c[n].line *
			  ((unsigned long long)ecx + 1) / 1024;
		n++;
	}
	return n;
}

struct llc {
	unsigned int level;
	unsigned int shift;	/* APIC ID bits below the sharing domain */
	unsigned long long kb;
	unsigned int id;	/* x2APIC ID, or the best the CPU reports */
	unsigned int index;
};

/* Find the last-level data/unified cache and the APIC ID of this CPU. */
static int get_llc(const struct cpudata *cpu, struct llc *llc)
{
	struct cache_info c[MAX_DETERMINISTIC_CACHES];
	unsigned int n = enum_caches(cpu, c, ARRAY_SIZE(c)), i;
	unsigned int share = 0, ebx, edx;

	memset(llc, 0, sizeof(*llc));
	for (i = 0; i < n; i++) {
		if (c[i].type == 2 || c[i].level < llc->level)
			continue;
		llc->level = c[i].level;
		llc->kb = c[i].kb;
		share = c[i].sharing;
	}
	if (!llc->level)
		return 0;
	llc->shift = get_count_order(share);

	if (cpu->topology == TOPOLOGY_X2APIC) {
		cpuid_count(cpu->number, cpu->x2apic_leaf, 0, NULL, NULL, NULL, &edx);
		llc->id = edx;
	} else {
		struct amd_threads t;

		if (cpu->vendor == VENDOR_AMD && amd_thread_info(cpu, &t) &&
		    t.topoext) {
			llc->id = t.ext_apic_id;
		} else {
			cpuid(cpu->number, 1, NULL, &ebx, NULL, NULL);
			llc->id = ebx >> 24;
		}
	}
	return 1;
}

static int compare_llc(const void *left, const void *right)
{
	const struct llc *a = left, *b = right;
	unsigned int a_domain, b_domain;

	if (a->level != b->level)
		return a->level < b->level ? -1 : 1;
	if (a->shift != b->shift)
		return a->shift < b->shift ? -1 : 1;
	a_domain = a->id >> a->shift;
	b_domain = b->id >> b->shift;
	if (a_domain != b_domain)
		return a_domain < b_domain ? -1 : 1;
	return (a->index > b->index) - (a->index < b->index);
}

static bool same_llc(const struct llc *a, const struct llc *b)
{
	return a->level == b->level && a->shift == b->shift &&
	       (a->id >> a->shift) == (b->id >> b->shift);
}

/* Print "0-3,8" style ranges for the CPUs in cpus[] selected by idx[]. */
static void print_cpu_ranges(const struct cpudata *cpus, const struct llc *members,
			     unsigned int count)
{
	unsigned int i = 0;

	while (i < count) {
		unsigned int first = cpus[members[i].index].number, last = first;

		while (i + 1 < count && cpus[members[i + 1].index].number == last + 1)
			last = cpus[members[++i].index].number;
		printf("%s%u", first != cpus[members[0].index].number ? "," : "", first);
		if (last != first)
			printf("-%u", last);
		i++;
	}
}

/* List which CPUs share each last-level cache instance. */
void show_cache_sharing(const struct cpudata *cpus, unsigned int n)
{
	struct llc *info = malloc(n * sizeof(*info));
	struct {
		unsigned int start, count;
	} *group = calloc(n, sizeof(*group));
	unsigned int i, end, used = 0, groups = 0;
	bool mixed_levels = false;

	if (!info || !group) {
		perror("malloc");
		exit(EXIT_FAILURE);
	}

	for (i = 0; i < n; i++) {
		if (get_llc(&cpus[i], &info[used]))
			info[used++].index = i;
	}
	qsort(info, used, sizeof(*info), compare_llc);

	for (i = 0; i < used; i = end) {
		for (end = i + 1; end < used && same_llc(&info[i], &info[end]); end++)
			;
		group[info[i].index].start = i;
		group[info[i].index].count = end - i;
		mixed_levels |= info[i].level != info[0].level;
		groups++;
	}

	if (groups) {
		printf("%s: ", opts.nr_cpu_list ? "Selected CPUs' last-level cache" :
		       "Last-level cache");
		if (!mixed_levels)
			printf("L%u, ", info[0].level);
		printf("%u instance%s\n", groups, groups == 1 ? "" : "s");
		for (i = 0; i < n; i++) {
			const struct llc *members = &info[group[i].start];
			char size[24];

			if (!group[i].count)
				continue;
			printf("\t");
			if (mixed_levels)
				printf("L%u ", members->level);
			printf("%s shared by CPUs ",
			       format_cache_size(members->kb, size, sizeof(size)));
			print_cpu_ranges(cpus, members, group[i].count);
			printf("\n");
		}

		printf("\n");
	}
	free(info);
	free(group);
}

unsigned int enum_legacy_caches(const struct cpudata *cpu, struct cache_info *c,
				unsigned int max)
{
	if (cpu->vendor == VENDOR_INTEL)
		return enum_intel_legacy_caches(cpu, c, max);
	if (cpu->vendor == VENDOR_AMD || cpu->vendor == VENDOR_CENTAUR)
		return enum_legacy_extended_caches(cpu, c, max);
	return 0;
}
