/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Deterministic cache enumeration and sharing.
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
static unsigned int enum_caches(const struct cpudata *cpu, struct cache_info *c,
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

struct cache_member {
	struct cache_info cache;
	unsigned int base;	/* APIC ID with the cache's sharing bits cleared */
	unsigned int shift;
	unsigned int cpu;
};

static bool cache_apic_id(const struct cpudata *cpu, unsigned int *id)
{
	unsigned int ebx;

	if (cpu->topology == TOPOLOGY_X2APIC)
		return !cpuid_count(cpu->number, cpu->x2apic_leaf, 0,
				    NULL, NULL, NULL, id);
	if (cpu->vendor == VENDOR_AMD && cpu->maxei >= 0x8000001e &&
	    (cpu->eflags_ecx & AMD_ECX_TOPOEXT))
		return !cpuid(cpu->number, 0x8000001e, id, NULL, NULL, NULL);
	if (cpuid(cpu->number, 1, NULL, &ebx, NULL, NULL))
		return false;
	*id = ebx >> 24;
	return true;
}

/* Call once the topology is known, as it selects the APIC ID. */
void collect_caches(struct cpudata *cpu)
{
	struct cache_info caches[MAX_DETERMINISTIC_CACHES];
	unsigned int n = enum_caches(cpu, caches, ARRAY_SIZE(caches));

	if (!n)
		return;
	cpu->caches = xrealloc(NULL, n, sizeof(*caches));
	memcpy(cpu->caches, caches, n * sizeof(*caches));
	cpu->nr_caches = n;
	cpu->have_cache_apic_id = cache_apic_id(cpu, &cpu->cache_apic_id);
}

static unsigned int cache_share_shift(const struct cpudata *cpu,
				     const struct cache_info *cache)
{
	/* Early Zen uses APIC ID bit 3 for the L3's core complex. */
	if (cache->level == 3 && cache->sharing <= 8 && cpu->vendor == VENDOR_AMD &&
	    family(cpu) == 0x17 && model(cpu) <= 0x1f)
		return 3;
	return get_count_order(cache->sharing);
}

static int compare_cache_group(const struct cache_member *a,
			       const struct cache_member *b)
{
	if (a->cache.level != b->cache.level)
		return a->cache.level < b->cache.level ? -1 : 1;
	if (a->cache.type != b->cache.type)
		return a->cache.type < b->cache.type ? -1 : 1;
	if (a->base != b->base)
		return a->base < b->base ? -1 : 1;
	if (a->shift != b->shift)
		return a->shift < b->shift ? -1 : 1;
	/* Keep overlapping domains with different cache parameters distinct. */
	if (a->cache.sharing != b->cache.sharing)
		return a->cache.sharing < b->cache.sharing ? -1 : 1;
	if (a->cache.kb != b->cache.kb)
		return a->cache.kb < b->cache.kb ? -1 : 1;
	if (a->cache.ways != b->cache.ways)
		return a->cache.ways < b->cache.ways ? -1 : 1;
	if (a->cache.line != b->cache.line)
		return a->cache.line < b->cache.line ? -1 : 1;
	return 0;
}

static int compare_cache_member(const void *left, const void *right)
{
	const struct cache_member *a = left, *b = right;
	int group = compare_cache_group(a, b);

	if (group)
		return group;
	return (a->cpu > b->cpu) - (a->cpu < b->cpu);
}

struct cache_group {
	const struct cache_member *first;	/* lowest-numbered member */
	unsigned int count;
};

static int compare_cache_order(const void *left, const void *right)
{
	const struct cache_member *a = ((const struct cache_group *)left)->first;
	const struct cache_member *b = ((const struct cache_group *)right)->first;

	if (a->cache.level != b->cache.level)
		return a->cache.level < b->cache.level ? -1 : 1;
	if (a->cache.type != b->cache.type)
		return a->cache.type < b->cache.type ? -1 : 1;
	return (a->cpu > b->cpu) - (a->cpu < b->cpu);
}

void for_each_cache_group(const struct cpudata *cpus, unsigned int n,
			  cache_group_fn emit, void *arg)
{
	struct cache_member *members = NULL;
	struct cache_group *groups;
	unsigned int *ids;
	unsigned int i, j, count = 0, capacity = 0, ngroups = 0;

	for (i = 0; i < n; i++) {
		const struct cpudata *cpu = &cpus[i];

		if (!cpu->have_cache_apic_id)
			continue;
		for (j = 0; j < cpu->nr_caches; j++) {
			const struct cache_info *cache = &cpu->caches[j];
			unsigned int shift;

			if (!cache->level || cache->type > 3)
				continue;
			shift = cache_share_shift(cpu, cache);
			if (count == capacity) {
				capacity = capacity ? capacity * 2 : n;
				members = xrealloc(members, capacity, sizeof(*members));
			}
			members[count++] = (struct cache_member){
				.cache = *cache,
				.base = (cpu->cache_apic_id >> shift) << shift,
				.shift = shift,
				.cpu = cpu->number,
			};
		}
	}

	if (!count)
		return;
	ids = xrealloc(NULL, n, sizeof(*ids));
	groups = xrealloc(NULL, count, sizeof(*groups));
	qsort(members, count, sizeof(*members), compare_cache_member);
	for (i = 0; i < count; i = j) {
		for (j = i + 1; j < count; j++)
			if (compare_cache_group(&members[i], &members[j]))
				break;
		groups[ngroups++] = (struct cache_group){ &members[i], j - i };
	}
	qsort(groups, ngroups, sizeof(*groups), compare_cache_order);
	for (i = 0; i < ngroups; i++) {
		const struct cache_member *m = groups[i].first;
		unsigned int used = 0;

		for (j = 0; j < groups[i].count; j++)
			if (!used || ids[used - 1] != m[j].cpu)
				ids[used++] = m[j].cpu;
		emit(&m->cache, ids, used, arg);
	}
	free(groups);
	free(ids);
	free(members);
}

const char *cache_type_name(unsigned int type)
{
	switch (type) {
	case 1:
		return "data";
	case 2:
		return "instruction";
	case 3:
		return "unified";
	default:
		return "unknown";
	}
}

/* Print "0-3,8" style ranges from sorted CPU IDs. */
static void print_cpu_ranges(const unsigned int *ids, unsigned int count)
{
	unsigned int i = 0;

	while (i < count) {
		unsigned int first = ids[i], last = first;

		while (i + 1 < count && ids[i + 1] == last + 1)
			last = ids[++i];
		printf("%s%u", first != ids[0] ? "," : "", first);
		if (last != first)
			printf("-%u", last);
		i++;
	}
}

struct sharing_report {
	bool started;
	bool complete;		/* every CPU of the system was queried */
	unsigned int nr_cpus;
	struct cache_info run;	/* cache type of the pending private run */
	unsigned int *ids;	/* CPU of each cache in that run, ascending */
	unsigned int *line;	/* scratch: each CPU once */
	unsigned int used;
	unsigned int capacity;
};

static void print_cache_line(const struct cache_info *cache, const char *how,
			     const unsigned int *ids, unsigned int n)
{
	char size[24];

	printf(" L%u %s %s %s ", cache->level, cache_type_name(cache->type),
	       format_cache_size(cache->kb, size, sizeof(size)), how);
	print_cpu_ranges(ids, n);
	putchar('\n');
}

/* A CPU with several such caches needs one line for each of them. */
static void flush_private(struct sharing_report *r)
{
	while (r->used) {
		unsigned int i, n = 0, rest = 0;

		for (i = 0; i < r->used; i++) {
			if (!n || r->line[n - 1] != r->ids[i])
				r->line[n++] = r->ids[i];
			else
				r->ids[rest++] = r->ids[i];
		}
		print_cache_line(&r->run, n > 1 ? "private to each of CPUs" :
				 "private to CPU", r->line, n);
		r->used = rest;
	}
}

static void print_cache_group(const struct cache_info *cache, const unsigned int *ids,
			      unsigned int n, void *arg)
{
	struct sharing_report *r = arg;
	/* CPUID may reserve more sharer IDs than there are CPUs to use them. */
	bool private = n == 1 &&
		       (cache->sharing == 1 || (r->complete && r->nr_cpus > 1));

	if (!r->started) {
		puts(opts.nr_cpu_list ? "Selected CPUs' cache sharing:" : "Cache sharing:");
		r->started = true;
	}

	if (!private || cache->level != r->run.level ||
	    cache->type != r->run.type || cache->kb != r->run.kb)
		flush_private(r);
	if (private) {
		r->run = *cache;
		if (r->used == r->capacity) {
			r->capacity = r->capacity ? r->capacity * 2 : r->nr_cpus;
			r->ids = xrealloc(r->ids, r->capacity, sizeof(*r->ids));
		}
		r->ids[r->used++] = ids[0];
	} else {
		print_cache_line(cache, "shared by CPUs", ids, n);
	}
}

void show_cache_sharing(const struct cpudata *cpus, unsigned int n, bool partial)
{
	struct sharing_report r = {
		.complete = !partial && !opts.nr_cpu_list,
		.nr_cpus = n,
		.line = xrealloc(NULL, n, sizeof(*r.line)),
	};

	for_each_cache_group(cpus, n, print_cache_group, &r);
	flush_private(&r);
	if (r.started)
		putchar('\n');
	free(r.ids);
	free(r.line);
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
