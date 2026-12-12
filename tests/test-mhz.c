/*
 * Check MHz measurement against fake counters.  The TSC is the real one.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

/* Thread creation fails on every fail_every'th call. */
static unsigned int creates, fail_every;

static int fake_pthread_create(pthread_t *tid, const pthread_attr_t *attr,
			       void *(*fn)(void *), void *arg)
{
	if (fail_every && ++creates % fail_every == 0)
		return EAGAIN;
	return pthread_create(tid, attr, fn, arg);
}

#define pthread_create(...)	fake_pthread_create(__VA_ARGS__)
#define MAX_WORKERS	3
#define WARMUP_US	1000.0
#define MEASURE_US	1000.0
#include "../MHz.c"

#define NR_CPUS		7

struct options opts;

/* Updated by the measuring threads. */
static unsigned int msr_reads;
static int fail;
static int can_measure = 1;

static void expect(int ok, const char *what)
{
	if (!ok) {
		fprintf(stderr, "mhz: %s\n", what);
		fail = 1;
	}
}

bool is_root(void)
{
	return true;
}

int bind_cpu(unsigned int cpu)
{
	(void)cpu;
	return 0;
}

int host_can_measure(void)
{
	return can_measure;
}

unsigned int host_recorded_MHz(unsigned int cpu)
{
	return 1000 + cpu;
}

/* Only leaf 6 answers: there are counters, and no leaf gives the TSC rate. */
int cpuid(unsigned int cpu, unsigned long long idx, unsigned int *eax,
	  unsigned int *ebx, unsigned int *ecx, unsigned int *edx)
{
	(void)cpu;
	if (eax)
		*eax = 0;
	if (ebx)
		*ebx = 0;
	if (ecx)
		*ecx = idx == 6;
	if (edx)
		*edx = 0;
	return CPUID_OK;
}

bool read_msr(unsigned int cpu, unsigned int idx, unsigned long long *val)
{
	(void)cpu;
	(void)idx;
	*val = __atomic_add_fetch(&msr_reads, 1, __ATOMIC_SEQ_CST);
	return true;
}

static void init_cpus(struct cpudata *cpus)
{
	unsigned int i;

	memset(cpus, 0, NR_CPUS * sizeof(*cpus));
	for (i = 0; i < NR_CPUS; i++) {
		cpus[i].number = i;
		cpus[i].cpuid_level = 6;
		cpus[i].flags_edx = X86_FEATURE_TSC;
	}
	msr_reads = 0;
}

int main(void)
{
	struct cpudata cpus[NR_CPUS];
	unsigned int i;

	init_cpus(cpus);
	estimate_MHz_cpus(cpus, NR_CPUS, NULL);
	expect(msr_reads > 0, "--mhz read no counters");
	for (i = 0; i < NR_CPUS; i++)
		expect(cpus[i].MHz && cpus[i].core_MHz, "--mhz rate missing");

	/* Every CPU is measured however often thread creation fails. */
	for (fail_every = 1; fail_every <= 4; fail_every++) {
		init_cpus(cpus);
		estimate_MHz_cpus(cpus, NR_CPUS, NULL);
		for (i = 0; i < NR_CPUS; i++)
			expect(cpus[i].MHz && cpus[i].core_MHz,
			       "rate lost with a failed thread");
	}

	/* A recorded rate needs no thread at all. */
	can_measure = 0;
	fail_every = 1;
	creates = 0;
	init_cpus(cpus);
	estimate_MHz_cpus(cpus, NR_CPUS, NULL);
	expect(!creates, "created a thread to replay a rate");
	for (i = 0; i < NR_CPUS; i++)
		expect(cpus[i].MHz == 1000 + i, "recorded rate missing");
	can_measure = 1;
	fail_every = 0;

	opts.capture = 1;
	init_cpus(cpus);
	estimate_MHz_cpus(cpus, NR_CPUS, NULL);
	expect(!msr_reads, "capture read the core clock counters");
	for (i = 0; i < NR_CPUS; i++)
		expect(cpus[i].MHz && !cpus[i].core_MHz, "capture TSC rate missing");

	return fail;
}
