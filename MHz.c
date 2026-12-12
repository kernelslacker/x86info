/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>

#include <string.h>
#include <pthread.h>
#ifdef __linux__
#include <sys/syscall.h>
#include <linux/perf_event.h>
#endif

#include <x86info.h>
#include <rdtsc.h>

#define MSR_MPERF	0xe7
#define MSR_APERF	0xe8

static int has_tsc(const struct cpudata *cpu)
{
	return cpu->flags_edx & X86_FEATURE_TSC;
}

/* CPUID 6 ECX[0]: the CPU has the APERF/MPERF counters. */
static int has_perf_counters(const struct cpudata *cpu)
{
	unsigned int ecx = 0;

	if (cpu->cpuid_level < 6)
		return 0;
	cpuid(cpu->number, 6, NULL, NULL, &ecx, NULL);
	return ecx & 1;
}

static void print_MHz(unsigned int mhz)
{
	if (!mhz) {
		printf("unknown");
	} else if (mhz < 1000) {
		printf("%uMHz", mhz);
	} else {
		unsigned int centi = ((unsigned long long)mhz + 5) / 10;

		printf("%u.%02uGHz", centi / 100, centi % 100);
	}
}

/*
 * With an invariant TSC the measured rate is the TSC rate, not the core
 * clock; APERF/MPERF, when readable, give the core clock over the run.
 */
void display_MHz_line(const struct cpudata *cpu)
{
	if (!has_tsc(cpu)) {
		printf("No TSC, MHz calculation cannot be performed.\n\n");
		return;
	}

	if (cpu->core_MHz) {
		print_MHz(cpu->core_MHz);
		printf(" processor (measured), TSC ");
		print_MHz(cpu->MHz);
		printf(".\n\n");
		return;
	}

	print_MHz(cpu->MHz);
	if (cpu->apm_edx & X86_APM_INVARIANT_TSC)
		printf(" TSC frequency.");
	else
		printf(" processor (estimate).");
	if (!is_root() && has_perf_counters(cpu))
		printf(" Run as root for the core clock.");
	printf("\n\n");
}

#ifdef __linux__
#define MSR_PMU_TYPE	"/sys/bus/event_source/devices/msr/type"
#define PERF_MSR_APERF	1
#define PERF_MSR_MPERF	2

/* Per-thread APERF/MPERF counters from the kernel's msr PMU; no root needed. */
static int perf_msr_open(unsigned int config)
{
	struct perf_event_attr attr;
	unsigned int type;
	FILE *f;
	int ok;

	f = fopen(MSR_PMU_TYPE, "r");
	if (!f)
		return -1;
	ok = fscanf(f, "%u", &type) == 1;
	fclose(f);
	if (!ok)
		return -1;

	memset(&attr, 0, sizeof(attr));
	attr.type = type;
	attr.size = sizeof(attr);
	attr.config = config;
	return (int)syscall(SYS_perf_event_open, &attr, 0, -1, -1, 0);
}

static __thread int perf_fds[2] = { -1, -1 };
static __thread int perf_tried;

/* Does not clear perf_tried: a failed open must not be retried on every read. */
static void perf_fds_close(void)
{
	if (perf_fds[0] >= 0)
		close(perf_fds[0]);
	if (perf_fds[1] >= 0)
		close(perf_fds[1]);
	perf_fds[0] = perf_fds[1] = -1;
}

static void perf_msr_open_pair(void)
{
	perf_tried = 1;
	perf_fds[0] = perf_msr_open(PERF_MSR_APERF);
	perf_fds[1] = perf_msr_open(PERF_MSR_MPERF);
	if (perf_fds[0] < 0 || perf_fds[1] < 0)
		perf_fds_close();
}

static void perf_msr_close(void)
{
	perf_fds_close();
	perf_tried = 0;
}

static int read_perf_msr_pmu(unsigned long long *aperf, unsigned long long *mperf)
{
	if (!perf_tried)
		perf_msr_open_pair();
	if (perf_fds[0] < 0)
		return 0;
	return read(perf_fds[0], aperf, sizeof(*aperf)) == sizeof(*aperf) &&
	       read(perf_fds[1], mperf, sizeof(*mperf)) == sizeof(*mperf);
}
#else
static void perf_msr_close(void)
{
}

static int read_perf_msr_pmu(unsigned long long *aperf, unsigned long long *mperf)
{
	(void)aperf;
	(void)mperf;
	return 0;
}
#endif

static unsigned int perf_msr_base(const struct cpudata *cpu)
{
	return cpu->vendor == VENDOR_AMD ? 0xc0000000 : 0;
}

enum perf_source {
	PERF_NONE,
	PERF_DIRECT,
	PERF_EVENT,
};

static bool read_perf_counters(const struct cpudata *cpu, enum perf_source source,
			       unsigned long long *aperf, unsigned long long *mperf)
{
	unsigned int base = perf_msr_base(cpu);

	if (source == PERF_DIRECT)
		return read_msr(cpu->number, base + MSR_APERF, aperf) &&
		       read_msr(cpu->number, base + MSR_MPERF, mperf);
	return source == PERF_EVENT && read_perf_msr_pmu(aperf, mperf);
}

static enum perf_source select_perf_source(const struct cpudata *cpu)
{
	unsigned long long aperf, mperf;

	if (!host_can_measure() || !has_perf_counters(cpu))
		return PERF_NONE;
	if (is_root() && read_perf_counters(cpu, PERF_DIRECT, &aperf, &mperf))
		return PERF_DIRECT;
	if (read_perf_counters(cpu, PERF_EVENT, &aperf, &mperf))
		return PERF_EVENT;
	return PERF_NONE;
}

/* Open the MSR driver for this CPU, so the measuring threads find it ready. */
static void probe_msr_access(const struct cpudata *cpu)
{
	unsigned long long val;

	if (!opts.capture && is_root() && has_perf_counters(cpu))
		read_msr(cpu->number, perf_msr_base(cpu) + MSR_APERF, &val);
}

/* Cores take most of a second to ramp up to boost clocks, so spin for a
 * while before measuring the core clock. The TSC rate needs no warm-up. */
#ifndef WARMUP_US
#define WARMUP_US	6000000.0
#endif
#ifndef MEASURE_US
#define MEASURE_US	100000.0
#endif

static double elapsed_us(const struct timespec *t0, const struct timespec *t1)
{
	return (double)(t1->tv_sec - t0->tv_sec) * 1e6 +
	       (double)(t1->tv_nsec - t0->tv_nsec) / 1e3;
}

static void spin(double us)
{
	struct timespec t0, t1;

	clock_gettime(CLOCK_MONOTONIC_RAW, &t0);
	do {
		clock_gettime(CLOCK_MONOTONIC_RAW, &t1);
	} while (elapsed_us(&t0, &t1) < us);
}

/* Hypervisors that publish the TSC rate in kHz in EAX of leaf 0x40000010. */
#define HYPERVISOR_TIMING_LEAF	0x40000010u

static const char *const timing_hypervisors[] = {
	"VMwareVMware",
	"ACRNACRNACRN",
};

static unsigned int hypervisor_tsc_MHz(const struct cpudata *cpu)
{
	unsigned int eax, i;

	if (cpu->hypervisor_max_leaf < HYPERVISOR_TIMING_LEAF)
		return 0;
	for (i = 0; i < ARRAY_SIZE(timing_hypervisors); i++) {
		if (strcmp(cpu->hypervisor_vendor, timing_hypervisors[i]))
			continue;
		cpuid(cpu->number, HYPERVISOR_TIMING_LEAF, &eax, NULL, NULL, NULL);
		return eax / 1000;
	}
	return 0;
}

/*
 * TSC rate in MHz from CPUID 0x15 (crystal clock ratio), then a hypervisor's
 * timing leaf, or failing that the base frequency from CPUID 0x16 on Intel
 * parts with an invariant TSC. Returns 0 if CPUID doesn't say.
 */
static unsigned int cpuid_tsc_MHz(const struct cpudata *cpu)
{
	unsigned int eax, ebx, ecx, mhz;

	if (cpu->cpuid_level >= 0x15) {
		cpuid(cpu->number, 0x15, &eax, &ebx, &ecx, NULL);
		if (eax && ebx && ecx)
			return (unsigned int)((unsigned long long)ecx * ebx /
					      eax / 1000000);
	}

	mhz = hypervisor_tsc_MHz(cpu);
	if (mhz)
		return mhz;

	if (cpu->vendor != VENDOR_INTEL || cpu->cpuid_level < 0x16)
		return 0;
	if (!(cpu->apm_edx & X86_APM_INVARIANT_TSC))
		return 0;
	cpuid(cpu->number, 0x16, &eax, NULL, NULL, NULL);
	return eax & 0xffff;
}

/*
 * Time the TSC against the monotonic clock over MEASURE_US. CPUID's
 * figure, when there is one, replaces the result but the window still
 * runs, as the core clock counters are sampled across it.
 */
static double read_tsc_rate(unsigned int known_MHz)
{
	unsigned long long int cycles[2]; /* gotta be 64 bit */
	struct timespec ts[2];
	double tsc_mhz;

	clock_gettime(CLOCK_MONOTONIC_RAW, &ts[0]);
	cycles[0] = rdtsc();

	spin(MEASURE_US);

	cycles[1] = rdtsc();
	clock_gettime(CLOCK_MONOTONIC_RAW, &ts[1]);

	/* Unsigned subtraction copes with rdtsc wrapping */
	tsc_mhz = (double)(cycles[1] - cycles[0]) / elapsed_us(&ts[0], &ts[1]);
	if (known_MHz)
		tsc_mhz = known_MHz;
	return tsc_mhz;
}

static unsigned int round_MHz(double mhz)
{
	mhz += 0.5;
	if (mhz >= 0.0 && mhz < (double)UINT_MAX + 1.0)
		return (unsigned int)mhz;
	return 0;
}

/*
 * Core clock in MHz: the TSC rate scaled by the APERF/MPERF growth since
 * the start counts. Returns 0 if the counters can't be read or didn't move.
 */
static unsigned int core_clock(const struct cpudata *cpu, enum perf_source source,
			       double tsc_mhz,
			       unsigned long long aperf0, unsigned long long mperf0)
{
	unsigned long long aperf1, mperf1;

	if (!read_perf_counters(cpu, source, &aperf1, &mperf1) ||
	    mperf1 <= mperf0 || aperf1 <= aperf0)
		return 0;
	return round_MHz(tsc_mhz * (double)(aperf1 - aperf0) /
			 (double)(mperf1 - mperf0));
}

/*
 * Set the rate of a CPU that needs no timing, which needs no thread either.
 * Returns false if the CPU has to be measured.
 */
static bool resolve_MHz(struct cpudata *cpu)
{
	unsigned int known_MHz;
	bool may_count;

	cpu->core_MHz = 0;
	if (!has_tsc(cpu)) {
		cpu->MHz = 0;
		return true;
	}

	/* Capture records only the TSC rate, so needs no core clock. */
	may_count = !opts.capture && has_perf_counters(cpu);
	known_MHz = cpuid_tsc_MHz(cpu);
	if (!host_can_measure()) {
		cpu->MHz = known_MHz ? known_MHz : host_recorded_MHz(cpu->number);
		return true;
	}
	cpu->MHz = may_count ? 0 : known_MHz;
	return known_MHz && !may_count;
}

/* Measure the TSC rate and, if available, the core clock. */
static void measure_MHz(struct cpudata *cpu)
{
	unsigned long long aperf0, mperf0;
	enum perf_source source;
	unsigned int known_MHz;
	double tsc_mhz;

	source = opts.capture ? PERF_NONE : select_perf_source(cpu);

	/* Nothing left to measure if CPUID gives the TSC rate */
	known_MHz = cpuid_tsc_MHz(cpu);
	if (known_MHz && source == PERF_NONE) {
		cpu->MHz = known_MHz;
		return;
	}

	if (source != PERF_NONE) {
		spin(WARMUP_US);
		if (!read_perf_counters(cpu, source, &aperf0, &mperf0))
			source = PERF_NONE;
	}

	tsc_mhz = read_tsc_rate(known_MHz);

	cpu->core_MHz = source == PERF_NONE ? 0 :
		core_clock(cpu, source, tsc_mhz, aperf0, mperf0);
	cpu->MHz = round_MHz(tsc_mhz);
}

#define WORKER_STACK_SIZE	(256 * 1024)
/* Stays well within the task limits of processes and cgroups. */
#ifndef MAX_WORKERS
#define MAX_WORKERS		256
#endif

struct worker {
	pthread_t tid;
	struct cpudata *cpu;
	int bind_errno;
};

static void *measure_thread(void *arg)
{
	struct worker *w = arg;

	if (bind_cpu(w->cpu->number)) {
		w->bind_errno = errno;
		return NULL;
	}
	measure_MHz(w->cpu);
	perf_msr_close();
	return NULL;
}

static void report_bind_failure(const struct worker *w)
{
	if (w->bind_errno)
		fprintf(stderr, "CPU #%u: cannot bind to CPU for MHz measurement: %s\n",
			w->cpu->number, strerror(w->bind_errno));
}

/*
 * Measure the clocks of all group leaders, in parallel as far as threads
 * allow. Each other CPU takes the figures from its group leader, whose
 * index is leader[i]. A NULL leader array measures every CPU.
 */
void estimate_MHz_cpus(struct cpudata *cpus, unsigned int n,
		       const unsigned int *leader)
{
	struct worker workers[MAX_WORKERS];
	unsigned int *pending = calloc(n, sizeof(*pending));
	unsigned int i, next, started, nr_pending = 0;
	pthread_attr_t attr;

	if (!pending) {
		perror("calloc");
		return;
	}

	for (i = 0; i < n; i++)
		if ((!leader || leader[i] == i) && !resolve_MHz(&cpus[i])) {
			probe_msr_access(&cpus[i]);
			pending[nr_pending++] = i;
		}

	/* The workers need little stack; 8 MiB each adds up across thousands. */
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, WORKER_STACK_SIZE);

	for (next = 0; next < nr_pending; ) {
		for (started = 0; started < MAX_WORKERS && next < nr_pending; started++) {
			struct worker *w = &workers[started];

			*w = (struct worker){ .cpu = &cpus[pending[next]] };
			if (pthread_create(&w->tid, &attr, measure_thread, w))
				break;
			next++;
		}

		/* No thread to be had: measure from this one. */
		if (!started) {
			workers[0] = (struct worker){ .cpu = &cpus[pending[next++]] };
			measure_thread(&workers[0]);
			report_bind_failure(&workers[0]);
		}

		for (i = 0; i < started; i++) {
			pthread_join(workers[i].tid, NULL);
			report_bind_failure(&workers[i]);
		}
	}

	if (leader) {
		for (i = 0; i < n; i++) {
			unsigned int lead = leader[i];

			if (lead == i)
				continue;
			cpus[i].MHz = cpus[lead].MHz;
			cpus[i].core_MHz = cpus[lead].core_MHz;
		}
	}

	pthread_attr_destroy(&attr);
	free(pending);
}

void ensure_MHz(struct cpudata *cpu)
{
	if (cpu->MHz || !has_tsc(cpu))
		return;

	cpu->MHz = cpuid_tsc_MHz(cpu);
	if (cpu->MHz)
		return;
	if (!host_can_measure()) {
		cpu->MHz = host_recorded_MHz(cpu->number);
		return;
	}

	if (!bind_cpu(cpu->number))
		cpu->MHz = round_MHz(read_tsc_rate(0));
}

/* True if a measured MHz is within 1% of a nominal SKU frequency. */
int MHz_matches(unsigned int measured, unsigned int nominal)
{
	unsigned int diff = measured > nominal ? measured - nominal :
						 nominal - measured;

	return nominal != 0 && diff <= nominal / 100;
}
