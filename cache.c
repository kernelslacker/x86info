/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Cache size formatting shared by the vendors.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <x86info.h>

/* "32KB", or "2MB" when the size is a whole number of megabytes. */
const char *format_cache_size(unsigned long long kb, char *buf, size_t len)
{
	if (kb >= 1024 && kb % 1024 == 0)
		snprintf(buf, len, "%lluMB", kb / 1024);
	else
		snprintf(buf, len, "%lluKB", kb);
	return buf;
}

struct llc {
	unsigned int level;
	unsigned int shift;	/* APIC ID bits below the sharing domain */
	unsigned long long kb;
	unsigned int id;	/* x2APIC ID, or the best the CPU reports */
};

/* Find the last-level data/unified cache and the APIC ID of this CPU. */
static int get_llc(const struct cpudata *cpu, struct llc *llc)
{
	unsigned int leaf, sub, eax, ebx, ecx, edx;
	unsigned int share = 0;

	if (cpu->vendor == VENDOR_INTEL && cpu->cpuid_level >= 4)
		leaf = 4;
	else if (cpu->vendor == VENDOR_AMD && family(cpu) >= 0x17 &&
		 cpu->maxei >= 0x8000001d)
		leaf = 0x8000001d;
	else
		return 0;

	memset(llc, 0, sizeof(*llc));
	for (sub = 0; sub < 32; sub++) {
		unsigned int type, level;

		cpuid_count(cpu->number, leaf, sub, &eax, &ebx, &ecx, &edx);
		type = eax & 0x1f;
		if (type == 0)
			break;
		level = (eax >> 5) & 7;
		if (type == 2 || level < llc->level)
			continue;
		llc->level = level;
		share = ((eax >> 14) & 0xfff) + 1;
		llc->kb = ((unsigned long long)(((ebx >> 22) & 0x3ff) + 1) *
			   (((ebx >> 12) & 0x3ff) + 1) * ((ebx & 0xfff) + 1) *
			   ((unsigned long long)ecx + 1)) / 1024;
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

static int same_llc(const struct llc *a, const struct llc *b)
{
	return a->level == b->level && a->shift == b->shift &&
	       (a->id >> a->shift) == (b->id >> b->shift);
}

/* Print "0-3,8" style ranges for the CPUs in cpus[] selected by idx[]. */
static void print_cpu_ranges(const struct cpudata *cpus, const unsigned int *idx,
			     unsigned int count)
{
	unsigned int i = 0;

	while (i < count) {
		unsigned int first = cpus[idx[i]].number, last = first;

		while (i + 1 < count && cpus[idx[i + 1]].number == last + 1)
			last = cpus[idx[++i]].number;
		printf("%s%u", first != cpus[idx[0]].number ? "," : "", first);
		if (last != first)
			printf("-%u", last);
		i++;
	}
}

/* List which CPUs share each last-level cache instance. */
void show_cache_sharing(const struct cpudata *cpus, unsigned int n)
{
	struct llc *info;
	unsigned int *group, *idx;
	unsigned int i, j, groups = 0;

	info = calloc(n, sizeof(*info));
	group = malloc(n * sizeof(*group));
	idx = malloc(n * sizeof(*idx));
	if (!info || !group || !idx) {
		perror("malloc");
		exit(EXIT_FAILURE);
	}

	/* group[] holds, for each group, the index of its first CPU. */
	for (i = 0; i < n; i++) {
		if (!get_llc(&cpus[i], &info[i]))
			continue;
		for (j = 0; j < groups; j++)
			if (same_llc(&info[group[j]], &info[i]))
				break;
		if (j == groups)
			group[groups++] = i;
	}

	if (groups) {
		printf("Last-level cache: L%u, %u instance%s\n",
		       info[group[0]].level, groups, groups == 1 ? "" : "s");
		for (j = 0; j < groups; j++) {
			unsigned int count = 0;
			char size[24];

			for (i = 0; i < n; i++)
				if (same_llc(&info[group[j]], &info[i]))
					idx[count++] = i;
			printf("\t%s shared by CPUs ",
			       format_cache_size(info[group[j]].kb, size,
						 sizeof(size)));
			print_cpu_ranges(cpus, idx, count);
			printf("\n");
		}
		printf("\n");
	}
	free(info);
	free(group);
	free(idx);
}
