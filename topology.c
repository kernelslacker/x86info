/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <x86info.h>
#include <intel.h>

/*
 * Level type 1 is SMT in Intel's 0x1F/0xB and Core in AMD's 0x80000026. Both
 * count the logical CPUs that share one core, so the same decoding serves.
 */
#define LEVEL_TYPE_SMT	1

/* Mask of the low 'bits' bits, safe for bits >= 32. */
static unsigned int low_mask(unsigned int bits)
{
	return bits >= 32 ? ~0u : (1u << bits) - 1;
}

/* Number of bits needed to index count items: ceil(log2(count)). */
unsigned int get_count_order(unsigned int count)
{
	return count <= 1 ? 0 : 32 - __builtin_clz(count - 1);
}

/*
 * Decode an extended topology leaf. Each subleaf gives the shift to the
 * next level of the 32-bit x2APIC ID and how many logical processors sit
 * at or below that level. Returns 0 if the leaf holds no usable levels.
 */
static int decode_x2apic_leaf(struct cpudata *cpu, unsigned int leaf)
{
	unsigned int eax, ebx, ecx, edx, sub, type;
	unsigned int smt_shift = 0, pkg_shift = 0;
	unsigned int smt_count = 1, logical = 0, id = 0, levels = 0;

	for (sub = 0; sub < 8; sub++) {
		cpuid_count(cpu->number, leaf, sub, &eax, &ebx, &ecx, &edx);
		type = (ecx >> 8) & 0xff;
		if (type == 0)
			break;
		if (type == LEVEL_TYPE_SMT) {
			smt_shift = eax & 0x1f;
			smt_count = ebx & 0xffff;
		}
		pkg_shift = eax & 0x1f;
		logical = ebx & 0xffff;
		id = edx;
		levels++;
	}
	if (!levels || !smt_count || !logical || pkg_shift < smt_shift)
		return 0;

	cpu->num_siblings = smt_count;
	cpu->x86_max_cores = cpu->core_type ? 0 : logical / smt_count;
	cpu->phys_proc_id = id >> pkg_shift;
	cpu->cpu_core_id = (id >> smt_shift) & low_mask(pkg_shift - smt_shift);
	/* Hybrid cores can reserve different numbers of SMT bits. Keep
	 * the remaining APIC bits in place so distinct cores cannot alias.
	 */
	if (cpu->core_type)
		cpu->cpu_core_id <<= smt_shift;
	cpu->topology = TOPOLOGY_X2APIC;
	cpu->x2apic_leaf = leaf;
	return 1;
}

/* Decode the extended topology leaf: AMD's 0x80000026, else 0x1F, else 0xB. */
static int get_x2apic_topology(struct cpudata *cpu)
{
	if (cpu->vendor == VENDOR_AMD && cpu->maxei >= 0x80000026 &&
	    decode_x2apic_leaf(cpu, 0x80000026))
		return 1;
	if (cpu->cpuid_level >= 0x1f && decode_x2apic_leaf(cpu, 0x1f))
		return 1;
	if (cpu->cpuid_level >= 0xb && decode_x2apic_leaf(cpu, 0xb))
		return 1;
	return 0;
}

/* Raw core type encodings: AMD 0x80000026 EBX[31:28], Intel 0x1A EAX[31:24]. */
#define AMD_CORE_PERFORMANCE	0
#define AMD_CORE_EFFICIENCY	1
#define AMD_CORE_LOW_POWER	2
#define AMD_HETEROGENEOUS_CORES	(1u << 30)	/* 0x80000026 EAX */
#define INTEL_CORE_ATOM		0x20
#define INTEL_CORE_CORE		0x40

/*
 * Intel: CPUID.7.EDX[15] flags a hybrid part; leaf 0x1A then names this
 * CPU's core. AMD: CPUID 0x80000026 EBX[31:28] of the core level, valid
 * when EAX[30] is set.
 */
void get_core_type(struct cpudata *cpu)
{
	unsigned int eax, ebx, edx;

	cpu->core_type = 0;
	if (cpu->vendor == VENDOR_AMD) {
		if (cpu->maxei < 0x80000026)
			return;
		cpuid_count(cpu->number, 0x80000026, 0, &eax, &ebx, NULL, NULL);
		if (!(eax & AMD_HETEROGENEOUS_CORES))
			return;
		switch (ebx >> 28) {
		case AMD_CORE_PERFORMANCE:
			cpu->core_type = CORE_TYPE_PERFORMANCE;
			break;
		case AMD_CORE_EFFICIENCY:
			cpu->core_type = CORE_TYPE_EFFICIENCY;
			break;
		case AMD_CORE_LOW_POWER:
			cpu->core_type = CORE_TYPE_LOW_POWER;
			break;
		default:
			cpu->core_type = CORE_TYPE_UNKNOWN;
		}
		return;
	}

	if (cpu->vendor != VENDOR_INTEL || cpu->cpuid_level < 0x1a)
		return;

	cpuid_count(cpu->number, 7, 0, NULL, NULL, NULL, &edx);
	if (!(edx & (1 << 15)))
		return;

	cpuid(cpu->number, 0x1a, &eax, NULL, NULL, NULL);
	switch (eax >> 24) {
	case INTEL_CORE_CORE:
		cpu->core_type = CORE_TYPE_PERFORMANCE;
		break;
	case INTEL_CORE_ATOM:
		cpu->core_type = CORE_TYPE_EFFICIENCY;
		break;
	default:
		cpu->core_type = CORE_TYPE_UNKNOWN;
	}
}

const char *core_type_name(const struct cpudata *cpu)
{
	int amd = cpu->vendor == VENDOR_AMD;

	switch (cpu->core_type) {
	case CORE_TYPE_EFFICIENCY:
		return amd ? "Efficiency (compact)" : "Efficiency (Atom)";
	case CORE_TYPE_PERFORMANCE:
		return amd ? "Performance" : "Performance (Core)";
	case CORE_TYPE_LOW_POWER:
		return "Low power";
	default:
		return "unknown";
	}
}

/* A core type is only worth reporting when the CPUs differ. */
void clear_uniform_core_types(struct cpudata *cpus, unsigned int n)
{
	unsigned int i;

	for (i = 1; i < n; i++)
		if (cpus[i].core_type != cpus[0].core_type)
			return;
	for (i = 0; i < n; i++)
		cpus[i].core_type = 0;
}

/*
 * AMD thread counts from 0x80000008 and, with TOPOEXT, 0x8000001E.
 * Returns 0 if the CPU has no 0x80000008.
 */
int amd_thread_info(const struct cpudata *cpu, struct amd_threads *t)
{
	unsigned int eax, ebx, ecx;

	if (cpu->maxei < 0x80000008)
		return 0;

	memset(t, 0, sizeof(*t));
	cpuid(cpu->number, 0x80000008, NULL, NULL, &ecx, NULL);
	/* Above 256 threads NC continues into bits 11:8 */
	t->threads = (ecx & 0xfff) + 1;
	t->apic_bits = (ecx >> 12) & 0xf;
	t->possible = t->apic_bits ? 1u << t->apic_bits : t->threads;
	t->per_core = 1;

	if (cpu->maxei >= 0x8000001e) {
		cpuid(cpu->number, 0x80000001, NULL, NULL, &ecx, NULL);
		if (ecx & (1u << 22)) {
			cpuid(cpu->number, 0x8000001e, &eax, &ebx, NULL, NULL);
			t->topoext = 1;
			t->ext_apic_id = eax;
			/* Family 15h reports compute units in EBX. */
			if (family(cpu) >= 0x17) {
				t->core_id = ebx & 0xff;
				t->per_core = ((ebx >> 8) & 0xff) + 1;
				if (t->per_core > t->threads)
					t->per_core = t->threads;
			}
		}
	}
	return 1;
}

/* AMD without an extended topology leaf. */
static int get_amd_topology(struct cpudata *cpu)
{
	struct amd_threads t;
	unsigned int ebx, bits, apicid;

	if (!amd_thread_info(cpu, &t))
		return 0;

	bits = t.apic_bits;
	if (!bits)
		bits = get_count_order(t.threads);

	cpuid(cpu->number, 1, NULL, &ebx, NULL, NULL);
	apicid = ebx >> 24;
	if (t.topoext)
		apicid = t.ext_apic_id;
	cpu->cpu_core_id = t.topoext && family(cpu) >= 0x17 ?
			   t.core_id : apicid & low_mask(bits);

	cpu->num_siblings = t.per_core;
	cpu->x86_max_cores = t.threads / t.per_core;
	cpu->phys_proc_id = apicid >> bits;
	cpu->topology = TOPOLOGY_LEGACY;
	return 1;
}

void get_topology(struct cpudata *cpu)
{
	if (cpu->cpuid_level < 1)
		return;

	if (get_x2apic_topology(cpu))
		return;

	if (cpu->vendor == VENDOR_AMD) {
		get_amd_topology(cpu);
		return;
	}

	if (cpu->vendor == VENDOR_INTEL) {
		get_intel_topology(cpu);
		cpu->topology = TOPOLOGY_LEGACY;
	}
}

static int cmp_u64(const void *a, const void *b)
{
	unsigned long long x = *(const unsigned long long *)a;
	unsigned long long y = *(const unsigned long long *)b;

	return (x > y) - (x < y);
}

/* One package, or with by_core one (package, core) pair, and its CPU count. */
struct group {
	unsigned long long key;
	unsigned int threads;
};

/*
 * The groups the CPUs fall into, in key order; *nr_groups is how many.
 * The caller frees the array.
 */
static struct group *group_cpus(const struct cpudata *cpus, unsigned int n,
				int by_core, unsigned int *nr_groups)
{
	unsigned long long *keys = malloc(n * sizeof(*keys));
	struct group *groups = malloc(n * sizeof(*groups));
	unsigned int i, nr = 0;

	if (!keys || !groups) {
		perror("malloc");
		exit(EXIT_FAILURE);
	}

	for (i = 0; i < n; i++)
		keys[i] = by_core ? ((unsigned long long)cpus[i].phys_proc_id << 32) |
				    cpus[i].cpu_core_id : cpus[i].phys_proc_id;
	qsort(keys, n, sizeof(*keys), cmp_u64);

	for (i = 0; i < n; i++) {
		if (i == 0 || keys[i] != keys[i - 1]) {
			groups[nr].key = keys[i];
			groups[nr++].threads = 0;
		}
		groups[nr - 1].threads++;
	}
	free(keys);
	*nr_groups = nr;
	return groups;
}

/* The smallest and largest CPU count of any group; there is at least one. */
static void group_thread_range(const struct group *groups, unsigned int nr,
			       unsigned int *min, unsigned int *max)
{
	unsigned int i;

	*min = *max = groups[0].threads;
	for (i = 1; i < nr; i++) {
		if (groups[i].threads < *min)
			*min = groups[i].threads;
		if (groups[i].threads > *max)
			*max = groups[i].threads;
	}
}

/* Print the levels of the extended topology leaf the CPU decodes from. */
static void show_topology_levels(const struct cpudata *cpu)
{
	static const char * const intel_names[] = {
		"Invalid", "SMT", "Core", "Module", "Tile", "Die"
	};
	static const char * const amd_names[] = {
		"Invalid", "Core", "Complex", "Die", "Socket"
	};
	const char * const *names = intel_names;
	unsigned int nr_names = ARRAY_SIZE(intel_names);
	unsigned int eax, ebx, ecx, edx, leaf, subleaf, level_type;

	leaf = cpu->x2apic_leaf;
	if (!leaf)
		return;
	if (leaf == 0x80000026) {
		names = amd_names;
		nr_names = ARRAY_SIZE(amd_names);
	}

	printf("Extended topology (leaf 0x%X):\n", leaf);
	for (subleaf = 0; subleaf < 8; subleaf++) {
		cpuid_count(cpu->number, leaf, subleaf, &eax, &ebx, &ecx, &edx);
		level_type = (ecx >> 8) & 0xff;
		if (level_type == 0)
			break;
		printf("  Level %u (%s): %u logical CPUs"
		       ", x2APIC shift=%u, x2APIC ID=%u\n",
		       ecx & 0xff,
		       level_type < nr_names ? names[level_type] : "Unknown",
		       ebx & 0xffff, eax & 0x1f, edx);
	}
}

/* Totals need every CPU: a missing one would count as package 0, core 0. */
bool have_topology(const struct cpudata *cpus, unsigned int n)
{
	unsigned int i;

	for (i = 0; i < n; i++)
		if (cpus[i].topology == TOPOLOGY_NONE)
			return false;
	return true;
}

/* Distinct packages and cores among the CPUs. */
void topology_counts(const struct cpudata *cpus, unsigned int n,
		     unsigned int *sockets, unsigned int *cores)
{
	struct group *g;

	g = group_cpus(cpus, n, 0, sockets);
	free(g);
	g = group_cpus(cpus, n, 1, cores);
	free(g);
}

void display_topology(struct cpudata *cpus, unsigned int n, bool partial)
{
	unsigned int i;
	const char *scope;
	unsigned int num_sockets;
	struct group *sockets, *core_groups;
	unsigned int total_threads = n;
	unsigned int cores;
	unsigned int min_siblings, max_siblings;
	unsigned int p_threads = 0, e_threads = 0, l_threads = 0;

	if (!have_topology(cpus, n))
		return;

	sockets = group_cpus(cpus, n, 0, &num_sockets);
	core_groups = group_cpus(cpus, n, 1, &cores);
	group_thread_range(core_groups, cores, &min_siblings, &max_siblings);

	if (opts.debug) {
		printf("cpu->phys_proc_id: ");
		for (i = 0; i < n; i++)
			printf("%u, ", cpus[i].phys_proc_id);
		printf("\n");
		printf("cpu->x86_max_cores: ");
		for (i = 0; i < n; i++) {
			if (cpus[i].x86_max_cores)
				printf("%u, ", cpus[i].x86_max_cores);
			else
				printf("unknown, ");
		}
		printf("\n");
		printf("cpu->cpu_core_id: ");
		for (i = 0; i < n; i++)
			printf("%u, ", cpus[i].cpu_core_id);
		printf("\n");

		for (i = 0; i < num_sockets; i++)
			printf("Socket %llu: %u threads\n", sockets[i].key,
			       sockets[i].threads);
	}

	free(sockets);
	free(core_groups);

	if (opts.nr_cpu_list)
		scope = partial ? "Queried selected CPUs span" : "Selected CPUs span";
	else
		scope = partial ? "Queried CPUs span" : "This system has";
	printf("%s %u socket%s, %u core%s, %u thread%s",
	       scope, num_sockets, num_sockets == 1 ? "" : "s",
	       cores, cores == 1 ? "" : "s",
	       total_threads, total_threads == 1 ? "" : "s");

	for (i = 0; i < n; i++) {
		if (cpus[i].core_type == CORE_TYPE_PERFORMANCE)
			p_threads++;
		else if (cpus[i].core_type == CORE_TYPE_EFFICIENCY)
			e_threads++;
		else if (cpus[i].core_type == CORE_TYPE_LOW_POWER)
			l_threads++;
	}

	/* A subset of the CPUs says nothing about how many threads a core has. */
	if (max_siblings > 1 && !opts.nr_cpu_list && !partial) {
		if (min_siblings == max_siblings)
			printf(" (%u threads per core)", max_siblings);
		else
			printf(" (%s%u-%u threads per core)",
			       p_threads || e_threads || l_threads ? "hybrid: " : "",
			       min_siblings, max_siblings);
	}
	printf("\n");

	if (p_threads || e_threads || l_threads) {
		printf("Hybrid: %u Performance threads, %u Efficiency threads",
		       p_threads, e_threads);
		if (l_threads)
			printf(", %u Low power threads", l_threads);
		printf("\n");
	}

	if (opts.debug || opts.verbose)
		show_topology_levels(&cpus[0]);
}
