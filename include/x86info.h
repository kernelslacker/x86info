#pragma once

#include <stdbool.h>
#include "cpuid_limits.h"
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>

enum vendor {
	VENDOR_UNKNOWN = 0 ,
	VENDOR_AMD,
	VENDOR_CENTAUR,
	VENDOR_CYRIX,
	VENDOR_INTEL,
	VENDOR_NATSEMI,
	VENDOR_RISE,
	VENDOR_TRANSMETA,
	VENDOR_SIS,
};

enum connector {
	CONN_UNKNOWN = 0,
	CONN_SOCKET_3,
	CONN_SOCKET_4,
	CONN_SOCKET_7,
	CONN_SOCKET_370,
	CONN_SOCKET_370_FCPGA,
	CONN_SOCKET_5_7,
	CONN_SUPER_SOCKET_7,
	CONN_SLOT_A,
	CONN_SOCKET_A,
	CONN_SOCKET_8,
	CONN_SLOT_1,
	CONN_SLOT_2,
	CONN_SOCKET_423,
	CONN_SOCKET_754,
	CONN_SOCKET_478,
	CONN_SOCKET_603,
	CONN_MICROFCBGA,
	CONN_SOCKET_939,
	CONN_SOCKET_940,
	CONN_SOCKET_F,
	CONN_SOCKET_AM2,
	CONN_SOCKET_S1G1,
	CONN_SOCKET_S1G2,
	CONN_SOCKET_S1G3,
	CONN_SOCKET_F_R2,
	CONN_SOCKET_AM3,
	CONN_SOCKET_G34,
	CONN_SOCKET_ASB2,
	CONN_SOCKET_C32,
	CONN_SOCKET_FP1,
	CONN_SOCKET_FS1,
	CONN_SOCKET_FM1,
	CONN_SOCKET_FT1,
	CONN_SOCKET_FP2,
	CONN_SOCKET_FS1r2,
	CONN_SOCKET_FM2,
};

#define CPU_NAME_LEN 80
#define CPUID_HYPERVISOR_BASE 0x40000000u
#define CPUID_TRANSMETA_BASE 0x80860000u
#define CPUID_KVM_SIGNATURE "KVMKVMKVM"
#define TOPOLOGY_NONE	0
#define TOPOLOGY_LEGACY	1	/* CPUID 1 / 4 derived */
#define TOPOLOGY_X2APIC	2	/* CPUID 0x1F / 0xB */

enum xcr0_status {
	XCR0_NOT_NEEDED,
	XCR0_READ,
	XCR0_UNREADABLE,
};

struct isa_level {
	unsigned int level;	/* highest verified level, 0 below the baseline */
	const char *blocker;	/* first unmet requirement for the next level */
	enum xcr0_status xcr0;
};

struct cpudata {
	unsigned int number;
	enum vendor vendor;
	unsigned int efamily;
	unsigned int family;
	unsigned int model;
	unsigned int emodel;
	unsigned int stepping;
	unsigned int type;
	unsigned int cachesize_L1_I, cachesize_L1_D;
	unsigned int cachesize_L2;
	unsigned int cachesize_L3;
	unsigned int phyaddr_bits;
	unsigned int viraddr_bits;
	unsigned int cpuid_level, maxei, maxei2;
	unsigned int hypervisor_max_leaf, transmeta_max_leaf;
	char hypervisor_vendor[13];
	char vendor_id[13];
	char name[CPU_NAME_LEN];
	char brand_string[49];
	enum connector connector;
	/* CPUID leaf 1, all zero if the CPU does not report it. */
	unsigned int leaf1_eax, leaf1_ebx, leaf1_ecx, leaf1_edx;
	unsigned int flags_ecx;
	unsigned int flags_edx;
	unsigned int eflags_ecx;
	unsigned int eflags_edx;
	unsigned int apm_edx;		/* CPUID 0x80000007 EDX */
	unsigned int MHz;		/* TSC rate */
	unsigned int core_MHz;		/* from APERF/MPERF, 0 if unknown */
	unsigned long long microcode;	/* 0 if unavailable */
	struct isa_level isa;
	bool defer_msr_diags;		/* grouped report: print them per CPU later */
	/* Intel specific bits */
	unsigned int brand;
	unsigned int intel_cpuid4_cores; /* CPUID 4 package core count */
	char serialno[30];

	unsigned int phys_proc_id;
	unsigned int topology;		/* TOPOLOGY_* */
	unsigned int x2apic_leaf;	/* leaf the x2APIC topology came from */
	unsigned int core_type;		/* CORE_TYPE_*, 0 if not hybrid */
	/*
	 * Legacy Intel: CPUID 4 core count (defaults to 1).
	 * Legacy AMD: CPUID 0x80000008 threads / threads per core from
	 * CPUID 0x8000001e, or the thread count if that leaf is unavailable.
	 * Extended topology: package logical count / SMT count from the
	 * reported topology leaf. Zero if unknown, including hybrid CPUs.
	 */
	unsigned int x86_max_cores;
	unsigned int cpu_core_id;
	unsigned int num_siblings;

	/* Deterministic caches, read once by collect_caches(). */
	struct cache_info *caches;
	unsigned int nr_caches;
	unsigned int cache_apic_id;
	bool have_cache_apic_id;
};

enum cpuid_status {
	CPUID_OK = 0,
	CPUID_DEVICE_ERROR = -1,
	CPUID_AFFINITY_ERROR = -2,
};

/* Both return a cpuid_status; on failure they set errno and zero outputs. */
int cpuid(unsigned int cpu, unsigned long long idx,
	unsigned int *eax, unsigned int *ebx, unsigned int *ecx, unsigned int *edx);
int cpuid_count(unsigned int CPU_number, unsigned int op, int count,
	unsigned int *eax, unsigned int *ebx, unsigned int *ecx, unsigned int *edx);


static inline unsigned int family(const struct cpudata *c)
{
	return c->family + c->efamily;
}

static inline unsigned int model(const struct cpudata *c)
{
	return (c->emodel << 4) + c->model;
}

static inline unsigned int tuple(const struct cpudata *c)
{
	return (c->family << 8) | (c->model << 4) | c->stepping;
}

#define ARRAY_SIZE(x) (sizeof(x)/sizeof(x[0]))

/* Append to cpu->name, at the end of whatever is already there. */
void cpu_name_append(struct cpudata *cpu, const char *str);
#define add_to_cpuname(x) cpu_name_append(cpu, x)

#define get_name(title,type,table) \
static const char *get_##title##_name(type id) \
{ \
	size_t i; \
	for (i = 0; i < ARRAY_SIZE(table); i++) \
		if (id == table[i].id) \
			return table[i].name; \
	return NULL; \
}

void identify_misc(struct cpudata *cpu);

struct flag_info {
	const char *name;
	const char *desc;
};

extern const struct flag_info cpuid_80000007_edx_flags[32];
struct flag_entry {
	const char *name;
	bool owned;
};

struct flag_list {
	struct flag_entry *entries;
	size_t count;
};
struct flag_list collect_feature_flags(const struct cpudata *cpu);
void free_flag_list(struct flag_list *list);
void get_feature_flags(struct cpudata *cpu);
void display_feature_flags(const struct cpudata *cpu, FILE *out);

int bind_cpu(unsigned int cpunr);

/*
 * Per-CPU descriptor cache slots hold fd + 1, so a zero-initialised
 * static table is all CPUDEV_CLOSED: > 0 is open.
 */
#define CPUDEV_CLOSED	0
#define CPUDEV_FAILED	-1

/* Directory holding the per-CPU nodes; only a test has a reason to change it. */
extern const char *cpudev_dir;

/*
 * pread() from <cpudev_dir>/<cpu>/<node>, caching the descriptor in
 * fds[MAX_CPUS]. Fails with errno ENODEV if the node can't be opened.
 */
ssize_t cpudev_pread(int *fds, unsigned int cpu, const char *node,
		     void *buf, size_t len, off_t off);

void cpuid_store(unsigned int *eax, unsigned int *ebx, unsigned int *ecx,
		 unsigned int *edx, const unsigned int regs[4]);
int native_cpuid(unsigned int cpunr, unsigned long long idx,
	unsigned int *eax, unsigned int *ebx,
	unsigned int *ecx, unsigned int *edx);

void *xrealloc(void *ptr, size_t count, size_t size);
void parse_command_line(int argc, char **argv);
unsigned int *parse_cpu_list(const char *s, unsigned int *count);
unsigned int *read_cpu_list_file(const char *path, unsigned int *count,
				 unsigned int *omitted);

int get_cpu_info_basics(struct cpudata *cpu);
void identify(struct cpudata *cpu);
void show_cache_info(FILE *out, struct cpudata *cpu);
#define MAX_DETERMINISTIC_CACHES 32

struct cache_info {
	unsigned int level;
	unsigned int type;		/* CPUID cache type: 1 data, 2 instruction, 3 unified */
	unsigned int ways;
	unsigned int line;
	unsigned int sharing;		/* logical CPUs that can share it */
	unsigned long long kb;
};
void collect_caches(struct cpudata *cpu);
unsigned int enum_legacy_caches(const struct cpudata *cpu, struct cache_info *c,
				unsigned int max);
void print_json(const struct cpudata *cpus, unsigned int n, bool partial);
struct isa_level get_isa_level(const struct cpudata *cpu);
const char *isa_level_name(unsigned int level);
bool isa_have_xcr0(const struct cpudata *cpus, unsigned int n);
bool isa_skipped(const struct cpudata *cpu, bool have_xcr0);
const struct cpudata *isa_limiting_cpu(const struct cpudata *cpus, unsigned int n,
				       bool have_xcr0);
void show_isa_level(const struct cpudata *cpus, unsigned int n, bool partial);
typedef void (*cache_group_fn)(const struct cache_info *cache,
			       const unsigned int *ids, unsigned int count, void *arg);
void for_each_cache_group(const struct cpudata *cpus, unsigned int n,
			  cache_group_fn emit, void *arg);
void show_cache_sharing(const struct cpudata *cpus, unsigned int n, bool partial);
const char *cache_type_name(unsigned int type);
const char *format_cache_size(unsigned long long kb, char *buf, size_t len);
void show_header(struct cpudata *cpu);
void show_info(struct cpudata *cpu, int header);

bool read_msr(unsigned int cpu, unsigned int idx, unsigned long long *val);
void capture_msr_pause(bool pause);
void capture_msr_note(unsigned int cpu, unsigned int idx, unsigned long long val);
void capture_msr_sort(void);
void capture_msr_emit(unsigned int cpu);
void binary(unsigned int n, uint64_t value);
void binary32(uint32_t value);
void binary64(uint64_t value);
void print_msr(unsigned int msr, unsigned long long val, int size,
	       bool labelled);
bool dumpmsr(unsigned int cpunum, unsigned int msr, int size, bool labelled,
	     unsigned long long *val);
void dump_mc_banks(unsigned int cpunum, unsigned int banks, bool smca);
enum vendor vendor_from_cpuid(unsigned int ebx, unsigned int edx, unsigned int ecx);
unsigned int sane_max_leaf(unsigned int max, unsigned int base);
struct cpu_signature {
	unsigned int stepping, model, family, efamily, emodel;
};
void decode_cpu_signature(unsigned int eax, bool amd, struct cpu_signature *sig);
int cpuid_leaf2(unsigned int cpu, unsigned int iteration, unsigned int regs[4]);
int dump_raw_cpuid(const struct cpudata *cpu, unsigned int begin, unsigned int end);

void dump_mtrrs(struct cpudata *cpu);
void dump_apics(const struct cpudata *cpu);

void display_MHz_line(const struct cpudata *cpu);
void estimate_MHz_cpus(struct cpudata *cpus, unsigned int n,
		       const unsigned int *leader);
void ensure_MHz(struct cpudata *cpu);
int MHz_matches(unsigned int measured, unsigned int nominal);

int HaveCPUID(void);
#ifdef CPUID_REPLAY
unsigned int *replay_cpu_ids(unsigned int *count);
#endif
int enumerate_cpus(void);
void get_microcode(struct cpudata *cpu);
void display_microcode(const struct cpudata *cpu);
void get_brand_string(struct cpudata *cpu);
void display_model_name(const struct cpudata *cpu);
void decode_connector(enum connector type);

unsigned int get_count_order(unsigned int count);
void get_topology(struct cpudata *head);
bool have_topology(const struct cpudata *cpus, unsigned int n);
void topology_counts(const struct cpudata *cpus, unsigned int n,
		     unsigned int *sockets, unsigned int *cores);

struct amd_threads {
	unsigned int threads;		/* implemented logical CPUs */
	unsigned int apic_bits;		/* APIC ID width, 0 if not reported */
	unsigned int possible;		/* threads the package could hold */
	unsigned int per_core;		/* threads per core, 1 without TOPOEXT */
	unsigned int topoext;
	unsigned int ext_apic_id;	/* 0x8000001E EAX, with TOPOEXT */
	unsigned int core_id;		/* 0x8000001E EBX[7:0], with TOPOEXT */
};
int amd_thread_info(const struct cpudata *cpu, struct amd_threads *t);
void get_core_type(struct cpudata *cpu);
const char *core_type_name(const struct cpudata *cpu);
void clear_uniform_core_types(struct cpudata *cpus, unsigned int n);
void display_topology(struct cpudata *cpus, unsigned int n, bool partial);

/* Upper bound for per-CPU descriptor tables. */
#define MAX_CPUS 8192

bool is_root(void);

/* Probes of the running machine; a replay build answers without them. */
int host_longnop(void);			/* 1 yes, 0 no, -1 unknown */
int host_microcode_version(unsigned int cpu, unsigned long long *ver);
bool host_xcr0(const struct cpudata *cpu, unsigned long long *value);
unsigned int host_recorded_MHz(unsigned int cpu); /* replay only, else 0 */
int host_can_measure(void);		/* may time or read counters */


/* command line args */
struct options {
	unsigned int *cpu_list;
	unsigned int nr_cpu_list;
	unsigned int show_apic;
	unsigned int show_bios;
	unsigned int show_machine_check;
	unsigned int show_bugs;
	unsigned int show_cacheinfo;
	unsigned int show_connector;
	unsigned int show_msr;
	unsigned int show_microcode;
	unsigned int show_mtrr;
	unsigned int show_pm;
	unsigned int show_cpuid;
	unsigned int show_mptable;
	unsigned int show_feature_flags;
	unsigned int show_isa_level;
	unsigned int show_MHz;
	unsigned int show_addr_sizes;
	unsigned int all_cpus;
	unsigned int json;
	unsigned int capture;
	unsigned int debug;
	unsigned int verbose;
	unsigned int need_root;
};

extern struct options opts;

/* The BIOS PST tables are decoded by the PowerNow path. */
static inline int want_powernow(void)
{
	return opts.show_pm || opts.show_bios;
}

#define CORE_TYPE_PERFORMANCE	1
#define CORE_TYPE_EFFICIENCY	2
#define CORE_TYPE_UNKNOWN	3
#define CORE_TYPE_LOW_POWER	4

#define X86_FEATURE_PSN		(1<<18)
#define X86_FEATURE_HT		(1<<28)
#define X86_FEATURE_TSC		(1<<4)
#define X86_APM_INVARIANT_TSC	(1<<8)	/* CPUID 0x80000007 EDX */
#define X86_FEATURE_MTRR	(1<<12)
#define X86_FEATURE_APIC	(1<<9)

#define __stringify_1(x...)     #x
#define __stringify(x...)       __stringify_1(x)
