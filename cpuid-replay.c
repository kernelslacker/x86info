/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Replay backend for dumps named by $X86INFO_CPUID_DUMP. The capture
 *  format includes raw CPUID lines and optional per-CPU metadata.
 *
 *  A "CPU #N:" line starts each CPU's section. Records before the first
 *  such line apply to every CPU.
 *  An optional "MHz: N" line gives the TSC rate a live run would measure.
 *  "Microcode: 0xVERSION" follows the same CPU scope as "MHz: N".
 *  "XCR0: 0xVALUE" records the enabled XSTATE components in the same scope.
 *  "MSR 0xADDR: 0xVALUE" records a register and follows the same CPU scope.
 *  A "root" line enables root-only output for the entire dump.
 *  "eax in: 0xLEAF, error" makes reading that leaf fail.
 */

#ifdef CPUID_REPLAY

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <x86info.h>

#define ALL_CPUS	(-1)

struct replay_entry {
	int cpu;
	unsigned int leaf, sub;
	size_t seq;
	bool error;
	unsigned int regs[4];
};

static struct replay_entry *entries;
static size_t nr_entries;

struct replay_mhz {
	int cpu;
	unsigned int mhz;
};

static struct replay_mhz *rates;
static size_t nr_rates;

struct replay_msr {
	int cpu;
	unsigned int idx;
	unsigned long long val;
	size_t sequence;
};

static struct replay_msr *msrs;
static size_t nr_msrs;
static bool replay_root;

static struct {
	unsigned long long version;
	bool present;
} microcode[MAX_CPUS + 1];

static struct {
	unsigned long long value;
	bool present;
} xcr0[MAX_CPUS + 1];

static unsigned int *cpu_ids;
static unsigned int nr_cpu_ids;

static void replay_add_cpu(unsigned int cpu)
{
	unsigned int i;

	for (i = 0; i < nr_cpu_ids; i++)
		if (cpu_ids[i] == cpu)
			return;

	cpu_ids = xrealloc(cpu_ids, nr_cpu_ids + 1, sizeof(*cpu_ids));
	cpu_ids[nr_cpu_ids++] = cpu;
}

static int entry_cmp(const void *a, const void *b)
{
	const struct replay_entry *x = a, *y = b;

	if (x->leaf != y->leaf)
		return x->leaf < y->leaf ? -1 : 1;
	if (x->sub != y->sub)
		return x->sub < y->sub ? -1 : 1;
	if (x->cpu != y->cpu)
		return x->cpu < y->cpu ? -1 : 1;
	/* qsort isn't stable; file order decides between duplicates. */
	if (x->seq != y->seq)
		return x->seq < y->seq ? -1 : 1;
	return 0;
}

/* First entry not ordered before (leaf, sub, cpu). */
static size_t entry_lower_bound(unsigned int leaf, unsigned int sub, int cpu)
{
	struct replay_entry key = { .cpu = cpu, .leaf = leaf, .sub = sub };
	size_t lo = 0, hi = nr_entries;

	while (lo < hi) {
		size_t mid = lo + (hi - lo) / 2;

		if (entry_cmp(&entries[mid], &key) < 0)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo;
}

static int msr_key_cmp(const void *a, const void *b)
{
	const struct replay_msr *x = a, *y = b;

	if (x->cpu != y->cpu)
		return x->cpu < y->cpu ? -1 : 1;
	if (x->idx != y->idx)
		return x->idx < y->idx ? -1 : 1;
	return 0;
}

static int msr_record_cmp(const void *a, const void *b)
{
	const struct replay_msr *x = a, *y = b;
	int order = msr_key_cmp(a, b);

	if (order || x->sequence == y->sequence)
		return order;
	return x->sequence < y->sequence ? -1 : 1;
}

static void sort_msrs(void)
{
	size_t read, used = 0;

	if (!nr_msrs)
		return;
	qsort(msrs, nr_msrs, sizeof(*msrs), msr_record_cmp);
	/* Keep the first per-CPU value or the last shared one for each key. */
	for (read = 0; read < nr_msrs; read++) {
		if (!used || msr_key_cmp(&msrs[used - 1], &msrs[read]))
			msrs[used++] = msrs[read];
		else if (msrs[read].cpu == ALL_CPUS)
			msrs[used - 1] = msrs[read];
	}
	nr_msrs = used;
}

static bool consume(const char **p, const char *literal)
{
	size_t len = strlen(literal);

	if (strncmp(*p, literal, len))
		return false;
	*p += len;
	return true;
}

static bool parse_number(const char **p, int base, unsigned long long max,
			 unsigned long long *value)
{
	char *end;
	unsigned long long n;

	*p += strspn(*p, " \t\r\n\v\f");
	if (!isxdigit((unsigned char)**p))
		return false;
	errno = 0;
	n = strtoull(*p, &end, base);
	if (end == *p || errno == ERANGE || n > max)
		return false;
	*p = end;
	*value = n;
	return true;
}

static bool parse_uint(const char **p, int base, unsigned int max,
		       unsigned int *value)
{
	unsigned long long n;

	if (!parse_number(p, base, max, &n))
		return false;
	*value = n;
	return true;
}

static bool at_end(const char *p)
{
	return p[strspn(p, " \t\r\n\v\f")] == '\0';
}

static bool parse_cpuid_entry(const char *p, struct replay_entry *e)
{
	static const char * const labels[] = { "eax =", "ebx =", "ecx =", "edx =" };
	unsigned int i;

	if (!consume(&p, "eax in: 0x") || !parse_uint(&p, 16, UINT_MAX, &e->leaf))
		return false;
	if (consume(&p, ", ecx in: 0x") && !parse_uint(&p, 16, UINT_MAX, &e->sub))
		return false;
	if (!consume(&p, ","))
		return false;
	if (consume(&p, " error")) {
		e->error = true;
		return at_end(p);
	}

	for (i = 0; i < ARRAY_SIZE(labels); i++) {
		if (*p != ' ' && *p != '\t')
			return false;
		p += strspn(p, " \t");
		if (!consume(&p, labels[i]) || !parse_uint(&p, 16, UINT_MAX, &e->regs[i]))
			return false;
	}
	return at_end(p);
}

/* True if the CPU's section, or the shared records, give leaf 0. */
static bool has_leaf0(int cpu)
{
	size_t i = entry_lower_bound(0, 0, cpu);

	if (i < nr_entries && !entries[i].leaf && !entries[i].sub &&
	    entries[i].cpu == cpu)
		return true;
	/* Shared entries sort first. */
	return nr_entries && !entries[0].leaf && !entries[0].sub &&
	       entries[0].cpu == ALL_CPUS;
}

/* A CPU without leaf 0 would be reported as one with no vendor or features. */
static void replay_check(const char *path)
{
	unsigned int i;

	if (!nr_entries) {
		fprintf(stderr, "%s: no CPUID records\n", path);
		exit(EXIT_FAILURE);
	}
	for (i = 0; i < (nr_cpu_ids ? nr_cpu_ids : 1); i++) {
		int cpu = nr_cpu_ids ? (int)cpu_ids[i] : 0;

		if (!has_leaf0(cpu)) {
			fprintf(stderr, "%s: CPU #%d has no CPUID leaf 0\n", path, cpu);
			exit(EXIT_FAILURE);
		}
	}
}

static void replay_load(void)
{
	static int loaded;
	const char *path = getenv("X86INFO_CPUID_DUMP");
	char line[256];
	int current = ALL_CPUS;
	unsigned int lineno = 0;
	size_t entry_capacity = 0, msr_capacity = 0;
	FILE *f;

	if (loaded)
		return;
	loaded = 1;

	if (!path) {
		fprintf(stderr, "X86INFO_CPUID_DUMP is not set\n");
		exit(EXIT_FAILURE);
	}
	f = fopen(path, "r");
	if (!f) {
		perror(path);
		exit(EXIT_FAILURE);
	}

	while (fgets(line, sizeof(line), f)) {
		struct replay_entry e = { .cpu = current };
		struct replay_msr msr = { .cpu = current };
		unsigned int cpu, mhz;
		unsigned long long value;
		const char *p = line;

		lineno++;
		if (!strchr(line, '\n') && !feof(f)) {
			fprintf(stderr, "%s:%u: line is too long\n", path, lineno);
			exit(EXIT_FAILURE);
		}

		if (at_end(line))
			continue;

		if (consume(&p, "CPU #") && parse_uint(&p, 10, MAX_CPUS - 1, &cpu) &&
		    consume(&p, ":") && at_end(p)) {
			current = cpu;
			replay_add_cpu(cpu);
			continue;
		}

		p = line;
		if (consume(&p, "root") && at_end(p)) {
			replay_root = true;
			continue;
		}

		p = line;
		if (consume(&p, "MSR 0x") && parse_uint(&p, 16, UINT_MAX, &msr.idx) &&
		    consume(&p, ": 0x") && parse_number(&p, 16, ULLONG_MAX, &msr.val) &&
		    at_end(p)) {
			if (nr_msrs == msr_capacity) {
				msr_capacity = msr_capacity ? msr_capacity * 2 : 32;
				msrs = xrealloc(msrs, msr_capacity, sizeof(*msrs));
			}
			msr.sequence = nr_msrs;
			msrs[nr_msrs++] = msr;
			continue;
		}

		p = line;
		if (consume(&p, "MHz:") && parse_uint(&p, 10, UINT_MAX, &mhz) && at_end(p)) {
			rates = xrealloc(rates, nr_rates + 1, sizeof(*rates));
			rates[nr_rates].cpu = current;
			rates[nr_rates++].mhz = mhz;
			continue;
		}

		p = line;
		if (consume(&p, "Microcode: 0x") &&
		    parse_number(&p, 16, ULLONG_MAX, &value) && at_end(p)) {
			unsigned int slot = current == ALL_CPUS ? MAX_CPUS : (unsigned int)current;

			if (!microcode[slot].present || current == ALL_CPUS) {
				microcode[slot].version = value;
				microcode[slot].present = true;
			}
			continue;
		}

		p = line;
		if (consume(&p, "XCR0: 0x") &&
		    parse_number(&p, 16, ULLONG_MAX, &value) && at_end(p)) {
			unsigned int slot = current == ALL_CPUS ? MAX_CPUS : (unsigned int)current;

			if (!xcr0[slot].present || current == ALL_CPUS) {
				xcr0[slot].value = value;
				xcr0[slot].present = true;
			}
			continue;
		}

		if (!parse_cpuid_entry(line, &e)) {
			fprintf(stderr, "%s:%u: unrecognized line\n", path, lineno);
			exit(EXIT_FAILURE);
		}

		if (nr_entries == entry_capacity) {
			entry_capacity = entry_capacity ? entry_capacity * 2 : 128;
			entries = xrealloc(entries, entry_capacity, sizeof(*entries));
		}
		e.seq = nr_entries;
		entries[nr_entries++] = e;
	}
	if (ferror(f)) {
		perror(path);
		(void)fclose(f);
		exit(EXIT_FAILURE);
	}
	fclose(f);

	if (nr_entries)
		qsort(entries, nr_entries, sizeof(*entries), entry_cmp);
	sort_msrs();
	replay_check(path);
}

int bind_cpu(unsigned int cpunr)
{
	(void)cpunr;
	return 0;
}

static bool replay_read_msr(unsigned int cpu, unsigned int idx,
			    unsigned long long *val)
{
	struct replay_msr key = { .cpu = (int)cpu, .idx = idx };
	const struct replay_msr *entry;

	replay_load();
	if (!nr_msrs)
		return false;
	entry = bsearch(&key, msrs, nr_msrs, sizeof(*msrs), msr_key_cmp);
	if (!entry) {
		key.cpu = ALL_CPUS;
		entry = bsearch(&key, msrs, nr_msrs, sizeof(*msrs), msr_key_cmp);
	}
	if (!entry)
		return false;
	*val = entry->val;
	return true;
}

bool read_msr(unsigned int cpu, unsigned int idx, unsigned long long *val)
{
	if (!replay_read_msr(cpu, idx, val))
		return false;
	capture_msr_note(cpu, idx, *val);
	return true;
}

/* The CPUs the dump describes: those it has sections for, else CPU 0. */
unsigned int *replay_cpu_ids(unsigned int *count)
{
	unsigned int n;
	unsigned int *ids;

	replay_load();

	n = nr_cpu_ids ? nr_cpu_ids : 1;
	ids = calloc(n, sizeof(*ids));
	if (!ids)
		return NULL;
	if (nr_cpu_ids)
		memcpy(ids, cpu_ids, n * sizeof(*ids));
	*count = n;
	return ids;
}

int cpuid(unsigned int CPU_number, unsigned long long idx,
	unsigned int *eax, unsigned int *ebx,
	unsigned int *ecx, unsigned int *edx)
{
	unsigned int leaf = (unsigned int)idx;
	unsigned int sub = (unsigned int)(idx >> 32);
	unsigned int regs[4] = { 0, 0, 0, 0 };
	bool error = false;
	size_t i;

	replay_load();

	/*
	 * A leaf in the CPU's own section wins (first duplicate), else the
	 * last shared one.
	 */
	i = entry_lower_bound(leaf, sub, (int)CPU_number);
	if (i < nr_entries && entries[i].leaf == leaf && entries[i].sub == sub &&
	    entries[i].cpu == (int)CPU_number) {
		memcpy(regs, entries[i].regs, sizeof(regs));
		error = entries[i].error;
	} else {
		/* Shared entries (cpu -1) sort just before CPU 0's. */
		i = entry_lower_bound(leaf, sub, 0);
		if (i > 0 && entries[i - 1].leaf == leaf &&
		    entries[i - 1].sub == sub && entries[i - 1].cpu == ALL_CPUS) {
			memcpy(regs, entries[i - 1].regs, sizeof(regs));
			error = entries[i - 1].error;
		} else if (leaf == 2 && sub)
			return cpuid(CPU_number, leaf, eax, ebx, ecx, edx);
	}

	cpuid_store(eax, ebx, ecx, edx, regs);
	if (error) {
		errno = EIO;
		return CPUID_DEVICE_ERROR;
	}
	return 0;
}

bool is_root(void)
{
	replay_load();
	return replay_root;
}

int host_longnop(void)
{
	return -1;
}

int host_microcode_version(unsigned int cpu, unsigned long long *ver)
{
	replay_load();
	if (cpu >= MAX_CPUS || !microcode[cpu].present)
		cpu = MAX_CPUS;
	if (!microcode[cpu].present)
		return 0;
	*ver = microcode[cpu].version;
	return 1;
}

bool host_xcr0(const struct cpudata *cpu, unsigned long long *value)
{
	unsigned int slot = cpu->number;

	replay_load();
	if (slot >= MAX_CPUS || !xcr0[slot].present)
		slot = MAX_CPUS;
	if (!xcr0[slot].present)
		return false;
	*value = xcr0[slot].value;
	return true;
}

int host_can_measure(void)
{
	return 0;
}

unsigned int host_recorded_MHz(unsigned int cpu)
{
	size_t i;
	unsigned int mhz = 0;

	replay_load();
	/* A rate in the CPU's own section wins over a shared one. */
	for (i = 0; i < nr_rates; i++) {
		if (rates[i].cpu == (int)cpu)
			return rates[i].mhz;
		if (rates[i].cpu == ALL_CPUS)
			mhz = rates[i].mhz;
	}
	return mhz;
}

#endif	/* CPUID_REPLAY */
