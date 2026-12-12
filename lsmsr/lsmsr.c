/*
 * Author: Andreas Herrmann <andreas.herrmann3@amd.com>
 *
 * Copyright (C) 2008 Advanced Micro Devices, Inc.
 *
 * Licensed under the terms of the GNU GENERAL PUBLIC LICENSE version 2.
 * See file COPYING for details.
 */

#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/types.h>
#include <sys/stat.h>

#include <getopt.h>

#include "msr.h"
#include "lsmsr-opts.h"
#include <x86info.h>
#include "AMD_k8.h"
#include "AMD_fam10h.h"
#include "AMD_fam11h.h"
#include "AMD_fam12h.h"
#include "AMD_fam14h.h"
#include "AMD_fam15h.h"
#include "generic_msr.h"

/* Todos:
 * - add (list and eventually write) support for write-only MSR
 * - add decoding support for bit fields
 * - proper check for MSR support
 * - add support for generic MSRs for non-Intel/AMD CPUs
 */

#define LSMSR_VERSION "0.816"

static struct {
	int fd;
	int show_all;
	int list;
	int verbosity;
	int cpu;
	enum vendor vendor;
	int family;
	int model;
	struct reg_spec *msr_table;
	const char *prog;
	const char *msr_name;
	const char *msr_search;
} g = {
	.fd  = -1,
};


#define _USAGE "[OPTION] <MSR>\n"

#define _HELP \
"  -a, --all                  show info for all known MSRs\n"\
"  -c, --cpu <CPU>            specify CPU for which MSRs are shown (default 0)\n"\
"  -f, --family <cpu family>  set cpu family to be used\n"\
"  -l, --list                 list addresses and fields (all by default)\n"\
"  -r, --register <name|addr> select register by name or address\n"\
"  -h, --help                 show help\n"\
"  -v, --version              show version info\n"\
"  -V, --verbosity <n>        set verbosity\n"\
"                             V=1 show all fields of the register\n"\
"                             V=2 dito and show reserved fields\n"\
"                             V=3 like V=1 but each field on separate line\n"\
"                             V=4 dito and show reserved fields\n"\
"\n"\
" Display model-specific registers on AMD and Intel x86 processors.\n"\
" If <MSR> is given information for all MSRs for which <MSR> matches the\n"\
" beginning of its name are displayed. Precedence of MSR selection is:\n"\
" \" -r <name|addr>\" overrules \"<MSR>\" overrules \"-a\".\n"\
"\n"

static void usage(void)
{
	fprintf(stderr, "Usage: %s "_USAGE, g.prog);
	fprintf(stderr, "Try '%s --help' for more information\n", g.prog);
	exit(1);
}

static void help(void)
{
	fprintf(stdout, "Usage: %s "_USAGE, g.prog);
	fprintf(stdout, "Help:\n"_HELP);
}

static void version(void)
{
	fprintf(stdout, "%s version %s\n", g.prog, LSMSR_VERSION);
}

static int get_msr_val(unsigned int msr, unsigned long long *val)
{
	ssize_t ret;
	const char *name;
	int err;

	*val = 0;
	ret = pread(g.fd, val, 8, (off_t) msr);
	/* A short read leaves errno stale. */
	err = ret < 0 ? errno : EIO;
	if (ret != 8) {
		name = get_reg_name(msr, g.msr_table);
		fflush(stdout);
		fprintf(stderr,
			"could not read MSR 0x%8.8x (%s): %s\n",
			msr, name ? name : "unknown", strerror(err));
		return 1;
	}

	return 0;
}

static int open_dev(int cpu)
{
	char s[32];

	snprintf(s, sizeof(s), "/dev/cpu/%d/msr", cpu);
	g.fd = open(s, O_RDONLY);
	if (g.fd < 0)
		fprintf(stderr, "could not open device %s: %s\n", s,
			strerror(errno));

	return g.fd;
}

#define PRINT_MSR(reg, val) \
do { \
	print_reg(reg, val, g.list, g.show_all, g.verbosity); \
} while(0)

static int _show_msr(struct reg_spec *reg)
{
	unsigned long long val = 0;
	if (!g.list)
		if (get_msr_val(reg->address, &val))
			return 1;
	PRINT_MSR(reg, val);
	return 0;
}

static int show_matching(const char *name)
{
	int i;
	size_t n = strnlen(name, MSR_MAX_LEN);
	int ret = 0;

	g.show_all = 1;
	for (i = 0; g.msr_table[i].name; i++) {
		if (strncmp(g.msr_table[i].name, name, n) == 0)
			ret |= _show_msr(&(g.msr_table[i]));
	}
	g.show_all = 0;
	return ret;
}

static const struct vendor_string {
	enum vendor id;
	const char *name;
} vendor_names[] = {
	{VENDOR_UNKNOWN, "(unknown)"},
	{VENDOR_AMD, "AMD"},
	{VENDOR_CENTAUR, "Centaur"},
	{VENDOR_CYRIX, "Cyrix"},
	{VENDOR_INTEL, "Intel"},
	{VENDOR_NATSEMI, "Natsemi"},
	{VENDOR_RISE, "Rise"},
	{VENDOR_TRANSMETA, "Transmeta"},
	{VENDOR_SIS, "SIS"},
};
get_name(vendor, enum vendor, vendor_names);

static int identify_cpu(void)
{
	struct cpu_signature sig;
	unsigned int a, b, c, d;
	unsigned int leaf = 0;
	int status;

	status = cpuid(g.cpu, leaf, NULL, &b, &c, &d);
	if (status == 0) {
		g.vendor = vendor_from_cpuid(b, d, c);
		leaf = 1;
		status = cpuid(g.cpu, leaf, &a, NULL, NULL, NULL);
	}
	if (status) {
		fprintf(stderr, "CPU #%d: CPUID leaf 0x%x: %s: %s\n", g.cpu, leaf,
			status == CPUID_AFFINITY_ERROR ? "cannot set CPU affinity" :
						       "device read failed",
			strerror(errno));
		return 1;
	}

	decode_cpu_signature(a, g.vendor == VENDOR_AMD, &sig);
	if (!g.family)
		g.family = sig.family + sig.efamily;
	g.model = sig.model | sig.emodel << 4;
	return 0;
}

static int set_msr_table(void)
{
	int supported = 0;

	if (identify_cpu())
		return 1;

	if (g.vendor == VENDOR_AMD) {
		supported = 1;
		switch (g.family) {
		case 0x0f:
			g.msr_table = AMD_k8_spec;
			break;
		case 0x10:
			g.msr_table = AMD_fam10h_spec;
			break;
		case 0x11:
			g.msr_table = AMD_fam11h_spec;
			break;
		case 0x12:
			g.msr_table = AMD_fam12h_spec;
			break;
		case 0x14:
			g.msr_table = AMD_fam14h_spec;
			break;
		case 0x15:
			g.msr_table = AMD_fam15h_spec;
			break;
		default:
			g.msr_table = generic_msr_spec;
		}
	}

	if (g.vendor == VENDOR_INTEL) {
		supported = 1;
		g.msr_table = generic_msr_spec;
	}

	if (!supported) {
		fprintf(stdout, "CPU not (yet) supported "
			"(vendor=\"%s\", family=%d, model=%d)\n",
			get_vendor_name(g.vendor), g.family, g.model);
		return 1;
	}

	return 0;
}

static struct reg_spec unknown_msr = {0, "unknown", "(at your own risk)", NULL, NULL};

#define OPT_MAX 32
int main(int argc, char *argv[])
{
	struct lsmsr_opts o;
	int i, ret;
	struct reg_spec *reg = NULL;

	ret = 1;
	if((g.prog = strrchr(argv[0], '/')))
		++g.prog;
	else
		g.prog = argv[0];

	if (!HaveCPUID()) {
		fprintf(stderr, "warning: no cpuid instruction available\n");
		fprintf(stdout, "no MSR information available for this CPU\n");
		return 0;
	}

	switch (lsmsr_parse_opts(argc, argv, &o)) {
	case LSMSR_OPT_OK:
		break;
	case LSMSR_OPT_HELP:
		help();
		return 0;
	case LSMSR_OPT_VERSION:
		version();
		return 0;
	case LSMSR_OPT_BAD:
		exit(EXIT_FAILURE);
	default:
		usage();
	}
	g.show_all = o.show_all;
	g.list = o.list;
	g.verbosity = o.verbosity;
	g.cpu = o.cpu;
	g.family = o.family;
	g.msr_name = o.msr_name;

	if (argc < 2)
		usage();

	if (argv[optind]) {
		if ((argc - optind) != 1)
			usage();
		if (strlen(argv[optind]) >= OPT_MAX) {
			fprintf(stderr,"error: invalid command line\n");
			goto out;
		}
		g.msr_search = argv[optind];
	}

	if (set_msr_table())
		goto out;

	if (g.msr_name) {
		reg = get_reg_by_name(g.msr_name, g.msr_table);
		if (!reg) {
			fflush(stdout);
			fprintf(stderr, "error: unknown register \"%s\"\n",
				g.msr_name);
			goto out;
		}
	}

	if (!g.list)
		if(open_dev(g.cpu) < 0)
			goto out;

	ret = 0;
	if (reg || o.has_reg) {
		if (!reg)
			reg = get_reg_spec(o.reg, g.msr_table);
		if (!reg) {
			fflush(stdout);
			fprintf(stderr, "warning: unknown MSR %x\n", o.reg);
			g.verbosity = 0;
			unknown_msr.address = o.reg;
			reg = &unknown_msr;
		}
		ret = _show_msr(reg);
	} else if (g.msr_search) {
		ret = show_matching(g.msr_search);
	} else if (g.show_all || g.list) {
		g.show_all = 1;
		for (i = 0; g.msr_table[i].name; i++)
			ret |= _show_msr(&g.msr_table[i]);
	}

 out:
	if (g.fd >=0)
		close(g.fd);
	if (fflush(stdout) || ferror(stdout)) {
		perror("stdout");
		return EXIT_FAILURE;
	}
	return ret;
}
