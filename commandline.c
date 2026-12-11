/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <x86info.h>

struct options opts;

enum {
	OPT_ALL_CPUS = 128,
	OPT_ADDR,
	OPT_APIC,
	OPT_BIOS,
	OPT_BUGS,
	OPT_CAPTURE,
	OPT_CONNECTOR,
	OPT_CPU_LIST,
	OPT_DEBUG,
	OPT_ISA_LEVEL,
	OPT_JSON,
	OPT_SHOW_MACHINE_CHECK,
	OPT_MHZ,
	OPT_MICROCODE,
	OPT_MPTABLE,
	OPT_MTRR,
	OPT_PM,
};

static struct option long_options[] = {
	{ "all",                no_argument, NULL, 'a' },
	{ "all-cpus",           no_argument, NULL, OPT_ALL_CPUS },
	{ "addr",               no_argument, NULL, OPT_ADDR },
	{ "apic",               no_argument, NULL, OPT_APIC },
	{ "bios",               no_argument, NULL, OPT_BIOS },
	{ "bugs",               no_argument, NULL, OPT_BUGS },
	{ "cache",              no_argument, NULL, 'c' },
	{ "capture",            no_argument, NULL, OPT_CAPTURE },
	{ "connector",          no_argument, NULL, OPT_CONNECTOR },
	{ "cpu-list",           required_argument, NULL, OPT_CPU_LIST },
	{ "debug",              no_argument, NULL, OPT_DEBUG },
	{ "flags",              no_argument, NULL, 'f' },
	{ "help",               no_argument, NULL, 'h' },
	{ "isa-level",          no_argument, NULL, OPT_ISA_LEVEL },
	{ "json",               no_argument, NULL, OPT_JSON },
	{ "mhz",                no_argument, NULL, OPT_MHZ },
	{ "microcode",          no_argument, NULL, OPT_MICROCODE },
	{ "mptable",            no_argument, NULL, OPT_MPTABLE },
	{ "msr",                no_argument, NULL, 'm' },
	{ "mtrr",               no_argument, NULL, OPT_MTRR },
	{ "pm",                 no_argument, NULL, OPT_PM },
	{ "raw-cpuid",          no_argument, NULL, 'r' },
	{ "show-machine-check", no_argument, NULL, OPT_SHOW_MACHINE_CHECK },
	{ "verbose",            no_argument, NULL, 'v' },
	{ NULL, 0, NULL, 0 },
};

/* Indexed by option value, so entries need not follow long_options order. */
static const char *const help_text[] = {
	['a'] = "Show everything (non-root skips root-only output)",
	['c'] = "Show TLBs, caches, and sharing at every cache level",
	['f'] = "Show CPU feature flags",
	['h'] = "Show a summary of options",
	['m'] = "Dump model specific registers (root)",
	['r'] = "Show register values from all CPUID calls",
	['v'] = "Show verbose descriptions",
	[OPT_ALL_CPUS] = "Report every CPU separately, even when identical",
	[OPT_ADDR] = "Show physical and virtual address sizes",
	[OPT_APIC] = "Dump the local APIC registers (root)",
	[OPT_BIOS] = "Show BIOS information (root)",
	[OPT_BUGS] = "Show known CPU bugs",
	[OPT_CAPTURE] = "Write replayable CPUID, TSC rate, microcode, XCR0, and MSR data",
	[OPT_CONNECTOR] = "Show the CPU socket or slot type",
	[OPT_CPU_LIST] = "Query only the specified CPU IDs or ranges (e.g. 0,4-7)",
	[OPT_DEBUG] = "Show extra debugging output",
	[OPT_ISA_LEVEL] = "Show the highest usable x86-64 ISA level and what limits it",
	[OPT_JSON] = "Print identity, topology, features and caches as JSON; also accepts --isa-level",
	[OPT_SHOW_MACHINE_CHECK] = "Show machine check exception information (root)",
	[OPT_MHZ] = "Measure the TSC rate and, with readable APERF/MPERF, the core clock after a 6-second warm-up",
	[OPT_MICROCODE] = "Show the microcode revision (AMD MSR fallback requires root)",
	[OPT_MPTABLE] = "Dump the MP table of CPUs known to the BIOS (root)",
	[OPT_MTRR] = "Dump the memory type range registers (root)",
	[OPT_PM] = "Show power management information",
};

static void usage(const char *programname, int exit_code)
{
	FILE *stream = exit_code == EXIT_SUCCESS ? stdout : stderr;

	fprintf(stream, "Usage: %s [<switches>]\n", programname);
	for (int i = 0; long_options[i].name; i++) {
		int val = long_options[i].val;
		const char *name = long_options[i].name;

		if (val == OPT_CPU_LIST)
			name = "cpu-list <list>";

		if (val < 128)
			fprintf(stream, "  -%c, --%-18s  %s\n", val,
			        name, help_text[val]);
		else
			fprintf(stream, "      --%-18s  %s\n", name, help_text[val]);
	}
	exit(exit_code);
}

void parse_command_line(int argc, char **argv)
{
	int opt;
	bool all = false;

	while ((opt = getopt_long(argc, argv, "acfhmrv", long_options, NULL)) != -1) {
		switch (opt) {
			case 'a':  /* --all */
				all = true;
				opts.show_addr_sizes = 1;
				opts.show_bugs = 1;
				opts.show_microcode = 1;
				opts.show_cacheinfo = 1;
				opts.show_connector = 1;
				opts.show_feature_flags = 1;
				opts.show_MHz = 1;
				opts.show_pm = 1;
				opts.show_cpuid = 1;
				break;
			case 'c':  /* --cache */
				opts.show_cacheinfo = 1;
				break;
			case 'f':  /* --flags */
				opts.show_feature_flags = 1;
				break;
			case 'h':  /* --help */
				usage(argv[0], EXIT_SUCCESS);
				break;
			case 'm':  /* --msr */
				opts.need_root = 1;
				opts.show_msr = 1;
				break;
			case 'r':  /* --raw-cpuid */
				opts.show_cpuid = 1;
				break;
			case 'v':  /* --verbose */
				opts.verbose = 1;
				break;
			case OPT_ALL_CPUS:  /* --all-cpus */
				opts.all_cpus = 1;
				break;
			case OPT_ADDR:  /* --addr */
				opts.show_addr_sizes = 1;
				break;
			case OPT_APIC:  /* --apic */
				opts.need_root = 1;
				opts.show_apic = 1;
				break;
			case OPT_BIOS:  /* --bios */
				opts.need_root = 1;
				opts.show_bios = 1;
				break;
			case OPT_BUGS:  /* --bugs */
				opts.show_bugs = 1;
				break;
			case OPT_CAPTURE:  /* --capture */
				opts.capture = 1;
				opts.all_cpus = 1;
				opts.show_MHz = 1;
				opts.show_microcode = 1;
				break;
			case OPT_CONNECTOR:  /* --connector */
				opts.show_connector = 1;
				break;
			case OPT_CPU_LIST:
				free(opts.cpu_list);
				opts.cpu_list = parse_cpu_list(optarg, &opts.nr_cpu_list);
				if (!opts.cpu_list) {
					fprintf(stderr, "Invalid CPU list: %s\n", optarg);
					exit(EXIT_FAILURE);
				}
				break;
			case OPT_DEBUG:  /* --debug */
				opts.debug = 1;
				break;
			case OPT_ISA_LEVEL:
				opts.show_isa_level = 1;
				break;
			case OPT_JSON:  /* --json */
				opts.json = 1;
				opts.show_microcode = 1;
				break;
			case OPT_SHOW_MACHINE_CHECK:  /* --show-machine-check */
				opts.need_root = 1;
				opts.show_machine_check = 1;
				break;
			case OPT_MHZ:  /* --mhz */
				opts.show_MHz = 1;
				break;
			case OPT_MICROCODE:  /* --microcode */
				opts.show_microcode = 1;
				break;
			case OPT_MPTABLE:  /* --mptable */
				opts.need_root = 1;
				opts.show_mptable = 1;
				break;
			case OPT_MTRR:  /* --mtrr */
				opts.need_root = 1;
				opts.show_mtrr = 1;
				break;
			case OPT_PM:  /* --pm */
				opts.show_pm = 1;
				break;
			default:
				usage(argv[0], EXIT_FAILURE);
				break;
		}
	}

	if (optind < argc)
		usage(argv[0], EXIT_FAILURE);

	if (opts.json && opts.capture) {
		fprintf(stderr, "--json and --capture cannot be used together.\n");
		exit(EXIT_FAILURE);
	}

	if (all && !opts.json) {
		opts.show_isa_level = 1;
		if (is_root()) {
			opts.show_apic = 1;
			opts.show_bios = 1;
			opts.show_msr = 1;
			opts.need_root = 1;
			opts.show_mptable = 1;
			opts.show_mtrr = 1;
			opts.show_machine_check = 1;
		} else {
			fprintf(stderr, "Not root: skipping the APIC, BIOS, MSR, MP table, MTRR and machine check output.\n");
		}
	}
}
