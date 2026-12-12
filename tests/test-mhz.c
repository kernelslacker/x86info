/*
 * Check MHz measurement against fake counters.  The TSC is the real one.
 */
#include <stdio.h>
#include <stdlib.h>

#define WARMUP_US	1000.0
#define MEASURE_US	1000.0
#include "../MHz.c"

#define NR_CPUS		4

struct options opts;

/* Updated by the measuring threads. */
static unsigned int msr_reads;
static int fail;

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
	return 1;
}

unsigned int host_recorded_MHz(unsigned int cpu)
{
	(void)cpu;
	return 0;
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

	opts.capture = 1;
	init_cpus(cpus);
	estimate_MHz_cpus(cpus, NR_CPUS, NULL);
	expect(!msr_reads, "capture read the core clock counters");
	for (i = 0; i < NR_CPUS; i++)
		expect(cpus[i].MHz && !cpus[i].core_MHz, "capture TSC rate missing");

	return fail;
}
