/*
 * x86info main.
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/resource.h>

#include <x86info.h>
#include "mptable.h"

#include <intel.h>
#include <amd.h>

/* Online CPU ids, which need not be contiguous. */
static unsigned int *get_online_cpus(unsigned int *count, unsigned int *omitted)
{
#ifdef CPUID_REPLAY
	(void)omitted;
	return replay_cpu_ids(count);
#else
	unsigned int *ids = read_cpu_list_file("/sys/devices/system/cpu/online", count, omitted);

	if (!ids && errno != EINVAL && errno != ENOMEM) {
		long n = sysconf(_SC_NPROCESSORS_ONLN);
		long i;

		if (n < 1 || n > MAX_CPUS) {
			errno = ERANGE;
			return NULL;
		}
		ids = malloc(n * sizeof(*ids));
		if (!ids)
			return NULL;
		for (i = 0; i < n; i++)
			ids[i] = i;
		*count = n;
	}
	return ids;
#endif
}

static void separator(void)
{
	puts("--------------------------------------------------------------------------");
}


struct group_output {
	char *text;
	size_t details_len;
};

static void display_feature_details(const struct cpudata *cpu, FILE *out)
{
	if (cpu->vendor == VENDOR_AMD)
		display_amd_cpuid_extras(cpu, out);
}

/* The raw dump goes between vendor feature details and the cache report. */
static struct group_output capture_group_output(struct cpudata *cpu)
{
	struct group_output output = { 0 };
	size_t len;
	long details_len;
	int failed;
	FILE *out = open_memstream(&output.text, &len);

	if (!out) {
		perror("open_memstream");
		exit(EXIT_FAILURE);
	}
	if (opts.show_feature_flags)
		display_feature_details(cpu, out);
	details_len = ftell(out);
	if (opts.show_cacheinfo)
		show_cache_info(out, cpu);
	if (opts.show_feature_flags)
		display_feature_flags(cpu, out);
	failed = ferror(out);
	if (fclose(out) || details_len < 0 || failed) {
		fprintf(stderr, "CPU #%u: cannot collect CPU report.\n", cpu->number);
		exit(EXIT_FAILURE);
	}
	output.details_len = details_len;
	return output;
}

static int dump_all_cpuid(const struct cpudata *cpu)
{
	int status = dump_raw_cpuid(cpu, 0, cpu->cpuid_level);

	if (cpu->hypervisor_max_leaf)
		status |= dump_raw_cpuid(cpu, CPUID_HYPERVISOR_BASE,
					 cpu->hypervisor_max_leaf);
	if (cpu->maxei >= 0x80000000)
		status |= dump_raw_cpuid(cpu, 0x80000000, cpu->maxei);
	if (cpu->transmeta_max_leaf)
		status |= dump_raw_cpuid(cpu, CPUID_TRANSMETA_BASE,
					 cpu->transmeta_max_leaf);
	if (cpu->maxei2 >= 0xC0000000)
		status |= dump_raw_cpuid(cpu, 0xC0000000, cpu->maxei2);
	return status;
}

static int display_detailed_info(struct cpudata *cpu, int header,
				  const struct group_output *report)
{
	int status = 0;

	show_info(cpu, header);
	if (report)
		fwrite(report->text, 1, report->details_len, stdout);
	else if (opts.show_feature_flags)
		display_feature_details(cpu, stdout);

	if (opts.show_cpuid)
		status = dump_all_cpuid(cpu);

	if (report) {
		fputs(report->text + report->details_len, stdout);
	} else {
		if (opts.show_cacheinfo)
			show_cache_info(stdout, cpu);
		if (opts.show_feature_flags)
			display_feature_flags(cpu, stdout);
	}

	if (opts.show_connector)
		decode_connector(cpu->connector);

	/* MTRR and APIC dumps */
	if (opts.show_mtrr)
		dump_mtrrs(cpu);

	if (opts.show_apic)
		dump_apics(cpu);

	if (opts.show_addr_sizes && cpu->maxei >= 0x80000008)
		printf("Address sizes : %u bits physical, %u bits virtual\n",
			cpu->phyaddr_bits, cpu->viraddr_bits);

	if (opts.show_MHz)
		display_MHz_line(cpu);
	return status;
}

static bool same_identity(const struct cpudata *a, const struct cpudata *b)
{
	return a->vendor == b->vendor && a->efamily == b->efamily &&
	       a->family == b->family && model(a) == model(b) &&
	       a->stepping == b->stepping && a->brand == b->brand &&
	       a->type == b->type && !strcmp(a->serialno, b->serialno) &&
	       !strcmp(a->name, b->name) &&
	       !strcmp(a->brand_string, b->brand_string) &&
	       !strcmp(a->hypervisor_vendor, b->hypervisor_vendor);
}

/* Compare identification and requested per-CPU data. */
static int same_cpu(const struct cpudata *a, const struct cpudata *b)
{
	if (opts.show_addr_sizes) {
		bool a_has_sizes = a->maxei >= 0x80000008;
		bool b_has_sizes = b->maxei >= 0x80000008;

		if (a_has_sizes != b_has_sizes ||
		    (a_has_sizes && (a->phyaddr_bits != b->phyaddr_bits ||
				     a->viraddr_bits != b->viraddr_bits)))
			return 0;
	}

	return same_identity(a, b) && a->microcode == b->microcode &&
	       a->core_type == b->core_type &&
	       (!opts.show_cpuid || (a->hypervisor_max_leaf == b->hypervisor_max_leaf &&
				    a->transmeta_max_leaf == b->transmeta_max_leaf));
}

/*
 * Set leader[i] to the index of the first CPU that is the same as cpus[i],
 * count[] to the size of each group, and return the number of groups.
 */
static unsigned int find_groups(struct cpudata *cpus, unsigned int n,
				unsigned int *leader, unsigned int *count,
				struct group_output *report)
{
	unsigned int i, j, groups = 0;

	for (i = 0; i < n; i++) {
		if (report)
			report[i] = capture_group_output(&cpus[i]);
		for (j = 0; j < i; j++) {
			if (leader[j] != j || !same_cpu(&cpus[j], &cpus[i]))
				continue;
			if (!report || (report[j].details_len == report[i].details_len &&
			    !strcmp(report[j].text, report[i].text)))
				break;
		}
		leader[i] = j;
		count[i] = 0;
		count[j]++;
		if (j == i) {
			groups++;
		} else if (report) {
			free(report[i].text);
			report[i].text = NULL;
		}
	}
	return groups;
}

/* True if all groups can share one identification header. */
static int groups_share_header(const struct cpudata *cpus, unsigned int n)
{
	unsigned int i;

	for (i = 1; i < n; i++)
		if (!same_identity(&cpus[0], &cpus[i]))
			return 0;
	return 1;
}

/* Return the CPUID status if basic identification fails. */
static int fill_in_cpu_info(struct cpudata *cpu)
{
	int status = get_cpu_info_basics(cpu);

	if (status)
		return status;
	get_core_type(cpu);
	cpu->MHz = 0;
	get_feature_flags(cpu);
	if (opts.show_isa_level && !opts.capture)
		cpu->isa = get_isa_level(cpu);
	identify(cpu);
	if (opts.show_microcode)
		get_microcode(cpu);
	get_topology(cpu);
	if (opts.show_cacheinfo || opts.json)
		collect_caches(cpu);
	return 0;
}


/* Filter in discovery order and report each unavailable requested ID once. */
static unsigned int select_online_cpus(unsigned int *online, unsigned int n,
				       unsigned int *nr_requested)
{
	bool requested[MAX_CPUS] = { false };
	unsigned int i, found = 0;

	*nr_requested = 0;
	for (i = 0; i < opts.nr_cpu_list; i++) {
		unsigned int cpu = opts.cpu_list[i];

		if (!requested[cpu])
			(*nr_requested)++;
		requested[cpu] = true;
	}

	for (i = 0; i < n; i++) {
		unsigned int cpu = online[i];

		if (cpu < MAX_CPUS && requested[cpu]) {
			online[found++] = cpu;
			requested[cpu] = false;
		}
	}

	for (i = 0; i < opts.nr_cpu_list; i++) {
		unsigned int cpu = opts.cpu_list[i];

		if (requested[cpu]) {
			fprintf(stderr, "CPU #%u: not online or not present; skipping.\n", cpu);
			requested[cpu] = false;
		}
	}
	return found;
}

/* Query the selected online CPUs; *count is the number that could be read. */
static struct cpudata *collect_cpus(unsigned int *count, bool *partial)
{
	struct cpudata *cpus;
	unsigned int *online;
	unsigned int i, n, nr_online, nr_requested, omitted = 0;

	online = get_online_cpus(&nr_online, &omitted);
	if (!online) {
		perror("Cannot enumerate online CPUs");
		exit(EXIT_FAILURE);
	}

	nr_requested = nr_online + omitted;
	if (omitted && !opts.nr_cpu_list)
		fprintf(stderr, "%u online CPUs exceed the supported CPU ID limit.\n", omitted);
	if (opts.nr_cpu_list)
		nr_online = select_online_cpus(online, nr_online, &nr_requested);

	cpus = nr_online ? calloc(nr_online, sizeof(*cpus)) : NULL;
	if (nr_online && !cpus) {
		perror("calloc");
		exit(EXIT_FAILURE);
	}

	for (i = 0, n = 0; i < nr_online; i++) {
		int status;

		cpus[n].number = online[i];
		status = fill_in_cpu_info(&cpus[n]);
		if (status) {
			const char *reason = status == CPUID_AFFINITY_ERROR ?
				"cannot set CPU affinity for CPUID" : "CPUID device read failed";

			fprintf(stderr, "CPU #%u: %s: %s; skipping.\n",
				online[i], reason, strerror(errno));
			memset(&cpus[n], 0, sizeof(cpus[n]));
			continue;
		}
		n++;
	}
	free(online);
	*partial = n < nr_requested;
	if (*partial)
		fprintf(stderr, "Successfully queried %u of %u %s CPUs.\n",
			n, nr_requested, opts.nr_cpu_list ? "requested" : "online");
	if (n == 0) {
		free(cpus);
		fprintf(stderr, "No usable CPUs found.\n");
		exit(EXIT_FAILURE);
	}
	*count = n;

	return cpus;
}

static int display_cpus(struct cpudata *cpus, unsigned int n, bool partial)
{
	unsigned int *leader, *group_size;
	struct group_output *report = NULL;
	unsigned int i, nr_groups;
	int display_one_cpu;
	int nrSMPCPUs;
	int status = 0;
	/* Register dumps are only printed for CPUs that get their own report. */
	bool per_cpu = opts.all_cpus ||
		(n > 1 && (opts.show_machine_check || opts.show_mtrr ||
			   opts.show_msr || opts.show_apic));

	if (!opts.nr_cpu_list)
		clear_uniform_core_types(cpus, n);

	leader = malloc(n * sizeof(*leader));
	group_size = malloc(n * sizeof(*group_size));
	if (!leader || !group_size) {
		perror("malloc");
		exit(EXIT_FAILURE);
	}
	if ((opts.show_feature_flags || opts.show_cacheinfo) && !per_cpu) {
		report = calloc(n, sizeof(*report));
		if (!report) {
			perror("calloc");
			exit(EXIT_FAILURE);
		}
	}
	if (per_cpu) {
		for (i = 0; i < n; i++)
			leader[i] = i;
		nr_groups = n;
	} else {
		nr_groups = find_groups(cpus, n, leader, group_size, report);
		/* Only a CPU without its own report needs them printed later. */
		for (i = 0; i < n; i++)
			cpus[i].defer_msr_diags = nr_groups < n;
	}
	if (opts.show_MHz)
		estimate_MHz_cpus(cpus, n, per_cpu ? NULL : leader);
	display_one_cpu = nr_groups == 1 && !per_cpu;

	if (opts.show_mptable && is_root())
		display_mptable();

	/* Now we display the info we gathered */
	if (display_one_cpu) {
		if (n >= 2)
			printf("Found %u identical CPUs\n", n);
		else if (opts.nr_cpu_list)
			printf("CPU #%u:\n", cpus[0].number);

		/* Check mptable if present. This way we get number of CPUs
		   on SMP systems that have booted UP kernels. Only a
		   single visible CPU can hide others; a failed open of
		   /dev/mem (lockdown) makes enumerate_cpus() return -1. */
		if (n == 1 && !partial && !opts.nr_cpu_list && is_root()) {
			nrSMPCPUs = enumerate_cpus();
			if (nrSMPCPUs > 0 && (unsigned int)nrSMPCPUs > n)
				printf("Found %d CPUs in MPTable!\n", nrSMPCPUs);
		}

		status = display_detailed_info(&cpus[0], 1, report);
	} else if (!per_cpu) {
		int common = groups_share_header(cpus, n);

		printf("Found %u CPUs of %u kinds.\n", n, nr_groups);
		if (common) {
			printf("\n");
			show_header(&cpus[0]);
		}
		for (i = 0; i < n; i++) {
			if (leader[i] != i)
				continue;
			printf("CPU #%u (%u in this group):\n", cpus[i].number,
			       group_size[i]);

			status |= display_detailed_info(&cpus[i], !common,
							report ? &report[i] : NULL);
		}
	} else {
		printf("Found %u CPUs.\n", n);
		for (i = 0; i < n; i++) {
			printf("CPU #%u:\n", cpus[i].number);

			status |= display_detailed_info(&cpus[i], 1, NULL);

			if (n > 1)
				separator();
		}
	}

	for (i = 0; i < n; i++)
		if (cpus[i].defer_msr_diags && cpus[i].vendor == VENDOR_AMD)
			show_amd_msr_diagnostics(&cpus[i], true);

	if (opts.show_cacheinfo)
		show_cache_sharing(cpus, n, partial);

	if (opts.show_isa_level)
		show_isa_level(cpus, n, partial);

	display_topology(&cpus[0], n, partial);

	if (report) {
		for (i = 0; i < n; i++)
			free(report[i].text);
		free(report);
	}
	free(leader);
	free(group_size);
	return status;
}

/*
 * Write the replay format the tests read. The selected diagnostics run with
 * stdout hidden so the MSRs they read get recorded.
 */
static int capture_cpus(struct cpudata *cpus, unsigned int n)
{
	int saved, null;
	int status = 0;
	unsigned int i;

	capture_msr_pause(true);
	estimate_MHz_cpus(cpus, n, NULL);
	capture_msr_pause(false);

	if (fflush(stdout) || ferror(stdout))
		return -1;
	saved = dup(STDOUT_FILENO);
	if (saved < 0) {
		perror("cannot silence the diagnostics");
		return -1;
	}
	null = open("/dev/null", O_WRONLY);
	if (null < 0 || dup2(null, STDOUT_FILENO) < 0) {
		perror("cannot silence the diagnostics");
		if (null >= 0)
			close(null);
		close(saved);
		return -1;
	}
	close(null);
	for (i = 0; i < n; i++)
		status |= display_detailed_info(&cpus[i], 1, NULL);
	if (fflush(stdout) || ferror(stdout))
		status = -1;
	if (dup2(saved, STDOUT_FILENO) < 0) {
		perror("cannot restore stdout");
		status = -1;
	}
	close(saved);
	if (status)
		return status;

	capture_msr_sort();
	if (is_root())
		printf("root\n");
	for (i = 0; i < n; i++) {
		unsigned long long xcr0;

		printf("CPU #%u:\n", cpus[i].number);
		if (dump_all_cpuid(&cpus[i]))
			return -1;
		if (cpus[i].MHz)
			printf("MHz: %u\n", cpus[i].MHz);
		if (cpus[i].microcode)
			printf("Microcode: 0x%llx\n", cpus[i].microcode);
		if (host_xcr0(&cpus[i], &xcr0))
			printf("XCR0: 0x%llx\n", xcr0);
		capture_msr_emit(cpus[i].number);
	}
	return 0;
}

/*
 * One cpuid and one msr descriptor per CPU are cached; the default soft
 * limit of 1024 runs out on large machines and forces slow-path opens.
 */
static void raise_nofile_limit(void)
{
	struct rlimit rl;

	if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur < rl.rlim_max) {
		rl.rlim_cur = rl.rlim_max;
		(void)setrlimit(RLIMIT_NOFILE, &rl);
	}
}

int main(int argc, char **argv)
{
	struct cpudata *cpus;
	unsigned int i, nr_cpus;
	bool partial;
	int status = EXIT_SUCCESS;

	raise_nofile_limit();
	parse_command_line(argc, argv);

	if (!opts.json && !opts.capture)
		printf("x86info " __stringify(VERSION) "\n");

	if (!HaveCPUID()) {
		if (opts.json || opts.capture) {
			fprintf(stderr, "No CPUID instruction available.\n");
			return EXIT_FAILURE;
		}
		printf("No CPUID instruction available.\n");
		printf("No further information available for this CPU.\n");
		exit(EXIT_SUCCESS);
	}

	if (!opts.json && opts.need_root && !is_root()) {
		fprintf(stderr, "Need to be root to use specified options.\n");
		exit(EXIT_FAILURE);
	}

	cpus = collect_cpus(&nr_cpus, &partial);
	if (opts.capture) {
		if (partial || capture_cpus(cpus, nr_cpus))
			status = EXIT_FAILURE;
	} else if (opts.json)
		print_json(cpus, nr_cpus, partial);
	else if (display_cpus(cpus, nr_cpus, partial))
		status = EXIT_FAILURE;
	for (i = 0; i < nr_cpus; i++)
		free(cpus[i].caches);
	free(cpus);
	free(opts.cpu_list);

	if (fflush(stdout) || ferror(stdout)) {
		perror("stdout");
		status = EXIT_FAILURE;
	}
	return status;
}
