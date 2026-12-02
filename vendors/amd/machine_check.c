/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Dump machine check registers.
 */

#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <x86info.h>
#include <amd.h>
#include <machine_check.h>

struct mc_bit {
	unsigned int bit;
	const char *label;
};

struct mc_unit {
	const char *name;
	const struct mc_bit *bits;
	unsigned int nr_bits;
};

static const struct mc_bit k7_dc_bits[] = {
	{ 0, "ECC 1 bit error reporting" },
	{ 1, "ECC multi bit error reporting" },
	{ 2, "Data cache data parity" },
	{ 3, "Data cache main tag parity" },
	{ 4, "Data cache snoop tag parity" },
	{ 5, "L1 TLB parity" },
	{ 6, "L2 TLB parity" },
};

static const struct mc_bit k7_ic_bits[] = {
	{ 0, "ECC 1 bit error reporting" },
	{ 1, "ECC multi bit error reporting" },
	{ 2, "Instruction cache data parity" },
	{ 3, "IC main tag parity" },
	{ 4, "IC snoop tag parity" },
	{ 5, "L1 TLB parity" },
	{ 6, "L2 TLB parity" },
	{ 7, "Predecode array parity" },
	{ 8, "Target selector parity" },
	{ 9, "Read data error" },
};

static const struct mc_bit k7_bu_bits[] = {
	{ 0, "External L2 tag parity error" },
	{ 1, "L2 partial tag parity error" },
	{ 2, "System ECC TLB reload error" },
	{ 3, "L2 ECC TLB reload error" },
	{ 4, "L2 ECC K7 deallocate" },
	{ 5, "L2 ECC probe deallocate" },
	{ 6, "System datareaderror reporting" },
};

static const struct mc_bit k7_ls_bits[] = {
	{ 0, "Read data error enable (loads)" },
	{ 1, "Read data error enable (stores)" },
};

/* AMD BKDG 26094, MC4_CTL. */
static const struct mc_bit k8_nb_bits[] = {
	{ 0, "Correctable DRAM ECC error" },
	{ 1, "Uncorrectable DRAM ECC error" },
	{ 2, "Link 0 CRC error" },
	{ 3, "Link 1 CRC error" },
	{ 4, "Link 2 CRC error" },
	{ 5, "Link 0 sync packet error" },
	{ 6, "Link 1 sync packet error" },
	{ 7, "Link 2 sync packet error" },
	{ 8, "Master abort" },
	{ 9, "Target abort" },
	{ 10, "GART table walk error" },
	{ 11, "Atomic read-modify-write error" },
	{ 12, "Watchdog timeout" },
};

#define MC_UNIT(n, b) { n, b, ARRAY_SIZE(b) }

/* Indexed by MCG_CTL bit, which is also the MC bank number. */
static const struct mc_unit legacy_units[] = {
	MC_UNIT("Data cache", k7_dc_bits),
	MC_UNIT("Instruction cache", k7_ic_bits),
	MC_UNIT("Bus unit", k7_bu_bits),
	MC_UNIT("Load/Store unit", k7_ls_bits),
	MC_UNIT("Northbridge", k8_nb_bits),
};

static void print_ctl_bits(const struct mc_bit *bits, unsigned int nr,
			   unsigned long long ctl)
{
	unsigned int i;

	for (i = 0; i < nr; i++)
		printf("  %s %sabled\n", bits[i].label,
		       ctl & (1ULL << bits[i].bit) ? "en" : "dis");
}

static void print_legacy_mcg_ctl(unsigned int cpunum, unsigned long long ctl,
				 unsigned int banks, unsigned int family)
{
	unsigned long long val;
	unsigned int i, units = ARRAY_SIZE(legacy_units);

	if (family < 0xf)
		units--;
	printf("MCG_CTL:\n");

	for (i = 0; i < units; i++) {
		const struct mc_unit *u = &legacy_units[i];

		printf(" %s check %sabled\n", u->name, ctl & (1<<i) ? "en" : "dis");
		if (!(ctl & (1<<i)) || banks <= i)
			continue;
		if (read_msr(cpunum, MC_CTL + 4 * i, &val))
			print_ctl_bits(u->bits, u->nr_bits, val);
	}
}

void decode_athlon_machine_check(const struct cpudata *cpu)
{
	unsigned long long val;
	unsigned int banks, ctlp = 0, apm_ebx = 0;
	unsigned int cpunum = cpu->number;
	unsigned int amd_family = family(cpu);

	if (!read_msr(cpunum, MCG_CAP, &val))
		return;

	ctlp = val & (1U << MCG_CTL_PBIT);
	if (ctlp == 0)
		printf("Erk, MCG_CTL not present! :%016llx:\n", val);

	banks = val & 0xff;

	printf("Number of reporting banks : %u\n\n", banks);

	if (read_msr(cpunum, MCG_STATUS, &val)) {
		if (val != 0) {
			printf("MCG_STATUS: ");
			dumpmsr(cpunum, MCG_STATUS, 64, false);
		}
	}

	/* The per-unit MCG_CTL bits below are the K7/K8 layout. */
	if (ctlp && read_msr(cpunum, MCG_CTL, &val)) {
		if (amd_family >= 0x10)
			printf("MCG_CTL: 0x%016llx\n", val);
		else
			print_legacy_mcg_ctl(cpunum, val, banks, amd_family);
	}
	printf("\n");

	if (cpu->maxei >= 0x80000007)
		cpuid(cpunum, 0x80000007, NULL, &apm_ebx, NULL, NULL);
	dump_mc_banks(cpunum, banks, apm_ebx & (1u << 3));
}
