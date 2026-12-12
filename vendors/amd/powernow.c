/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Decode powernow registers.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#if defined(HAVE_LIBPCI) && !defined(CPUID_REPLAY)
#include <setjmp.h>
#include <pci/pci.h>
#endif
#include <x86info.h>
#include "amd.h"
#include "powernow.h"

const double mobile_vid_table[32] = {
	2.000, 1.950, 1.900, 1.850, 1.800, 1.750, 1.700, 1.650,
	1.600, 1.550, 1.500, 1.450, 1.400, 1.350, 1.300, 0.000,
	1.275, 1.250, 1.225, 1.200, 1.175, 1.150, 1.125, 1.100,
	1.075, 1.050, 1.025, 1.000, 0.975, 0.950, 0.925, 0.000,
};

const double fid_codes[32] = {
	11.0, 11.5, 12.0, 12.5, 5.0, 5.5, 6.0, 6.5,
	7.0, 7.5, 8.0, 8.5, 9.0, 9.5, 10, 10.5,
	3.0, 19.0, 4.0, 20.0, 13.0, 13.5, 14.0, 21.0,
	15.0, 22.5, 16.0, 16.5, 17.0, 18.0, -1, -1,
};

/* A FID code's multiplier as text, or "reserved" for an unused code. */
static const char *fid_text(unsigned int fid, char *buf, size_t len)
{
	if (fid_codes[fid] < 0)
		return "reserved";
	snprintf(buf, len, "%.1fx", fid_codes[fid]);
	return buf;
}

static void decode_fidvid(struct cpudata *cpu)
{
	union msr_vidctl vidctl;
	union msr_fidvidstatus fidvidstatus;
	char maxfid[16], startfid[16], curfid[16];
	bool have_ctl, have_status;

	have_ctl = dumpmsr(cpu->number, MSR_FID_VID_CTL, 64, true, &vidctl.val);
	have_status = dumpmsr(cpu->number, MSR_FID_VID_STATUS, 64, true,
			      &fidvidstatus.val);
	printf("\n");

	if (!have_ctl) {
		printf("Something went wrong reading MSR_FID_VID_CTL\n");
		return;
	}

	printf("FID changes %s happen\n", vidctl.bits.FIDC ? "will" : "won't");
	printf("VID changes %s happen\n", vidctl.bits.VIDC ? "will" : "won't");

	if (vidctl.bits.VIDC)
		printf("Current VID: %0.3fV\n",
			mobile_vid_table[vidctl.bits.VID]);
	if (vidctl.bits.FIDC)
		printf("Current FSB multiplier code: %s\n",
			fid_text(vidctl.bits.FID, curfid, sizeof(curfid)));

	/* Now dump the status */
	if (!have_status) {
		printf("Something went wrong reading MSR_FID_VID_STATUS\n");
		return;
	}

	printf("Voltage ID codes: Maximum=%0.3fV Startup=%0.3fV Currently=%0.3fV\n",
		mobile_vid_table[fidvidstatus.bits.MVID],
		mobile_vid_table[fidvidstatus.bits.SVID],
		mobile_vid_table[fidvidstatus.bits.CVID]);

	printf("Frequency ID codes: Maximum=%s Startup=%s Currently=%s\n",
		fid_text(fidvidstatus.bits.MFID, maxfid, sizeof(maxfid)),
		fid_text(fidvidstatus.bits.SFID, startfid, sizeof(startfid)),
		fid_text(fidvidstatus.bits.CFID, curfid, sizeof(curfid)));

	if (opts.show_bios && cpu->maxei >= 0x80000001) {
		unsigned int signature;

		if (cpuid(cpu->number, 0x80000001, &signature, NULL, NULL, NULL))
			return;
		printf("Decoding BIOS PST tables (maxfid=%x, startvid=%x)\n",
			fidvidstatus.bits.MFID, fidvidstatus.bits.SVID);
		dump_PSB(signature, fidvidstatus.bits.MFID, fidvidstatus.bits.SVID);
	}
}

/* AMD BKDG 32559: NPT adds a 6-bit VID range in 12.5 mV steps. */
static double k8_vid_voltage(unsigned int vid, bool npt)
{
	if (!npt) {
		vid &= 0x1f;
		if (vid == 0x1f)
			return 0;
	}
	if (vid < 32)
		return (1550 - 25 * vid) / 1000.0;
	return (1550 - 25 * (vid - 31)) / 2000.0;
}

static const char *k8_fid_text(unsigned int fid, bool fractional,
			       char *buf, size_t len)
{
	if (fid > 42 || ((fid & 1) && !fractional))
		return "reserved";
	snprintf(buf, len, "%u%sx", 4 + fid / 2, (fid & 1) ? ".5" : "");
	return buf;
}

static void k8_decode_fidvid(struct cpudata *cpu)
{
	union k8_msr_fidvidstatus fidvidstatus;
	bool npt = model(cpu) >= 0x40;
	bool fractional = npt && (cpu->apm_edx & (1U << 6));
	int precision = npt ? 4 : 3;
	char maxfid[16], startfid[16], curfid[16];
	bool have_status;

	dumpmsr(cpu->number, MSR_FID_VID_CTL, 64, true, NULL);
	have_status = dumpmsr(cpu->number, MSR_FID_VID_STATUS, 64, true,
			      &fidvidstatus.val);
	printf("\n");

	if (!have_status) {
		printf("Something went wrong reading MSR_FID_VID_STATUS\n");
		return;
	}

	printf("Voltage ID codes: Maximum=%.*fV Startup=%.*fV Currently=%.*fV\n",
		precision, k8_vid_voltage(fidvidstatus.bits.maxvid, npt),
		precision, k8_vid_voltage(fidvidstatus.bits.svid, npt),
		precision, k8_vid_voltage(fidvidstatus.bits.cvid, npt));

	printf("Frequency ID codes: Maximum=%s Startup=%s Currently=%s\n",
		k8_fid_text(fidvidstatus.bits.mfid, fractional, maxfid, sizeof(maxfid)),
		k8_fid_text(fidvidstatus.bits.sfid, fractional, startfid, sizeof(startfid)),
		k8_fid_text(fidvidstatus.bits.cfid, fractional, curfid, sizeof(curfid)));
}

static int get_did(int family, union msr_pstate pstate)
{
	int t;

	if (family == 0x14) {
		unsigned int msd = (pstate.val >> 4) & 0x1f;
		unsigned int lsd = pstate.val & 0xf;

		/* AMD BKDG 43170: the divisor is (MSD + 1) + LSD / 4. */
		t = lsd <= 3 ? (int)(4 * (msd + 1) + lsd) : -1;
	} else if (family == 0x12)
		t = pstate.val & 0xf;
	else
		t = pstate.bits.did;

	return t;
}

/*
 * Read a config space byte from the first AMD device whose ID is in ids.
 * Returns 1 and sets *val if found; always 0 without libpci.
 */
#if defined(HAVE_LIBPCI) && !defined(CPUID_REPLAY)
static struct pci_access *pacc;
static sigjmp_buf pci_error_env;
static bool pci_unavailable;

static void PCI_NONRET handle_pci_error(char *message, ...)
{
	(void)message;
	siglongjmp(pci_error_env, 1);
}

static void free_pci_access(void)
{
	if (pacc) {
		struct pci_access *access = pacc;

		pacc = NULL;
		pci_cleanup(access);
	}
}

/*
 * The bus scan is slow and the callers run once per P-state per CPU, so
 * scan once and keep it until exit. Not thread-safe: only called from
 * the single-threaded per-CPU pass.
 */
static int read_amd_pci_byte(const int *ids, unsigned int nr_ids,
			     unsigned int reg, uint8_t *val)
{
	struct pci_dev *z;
	unsigned int i;

	if (pci_unavailable)
		return 0;
	if (sigsetjmp(pci_error_env, 1)) {
		pci_unavailable = true;
		free_pci_access();
		fputs("PCI access unavailable\n", stderr);
		return 0;
	}

	if (!pacc) {
		pacc = pci_alloc();
		pacc->error = handle_pci_error;
		pci_init(pacc);
		pci_scan_bus(pacc);
		atexit(free_pci_access);
	}

	for (i = 0; i < nr_ids; i++) {
		struct pci_filter filter = { .domain = -1, .bus = -1, .slot = -1, .func = -1, .vendor = 0x1022, .device = ids[i], };

		for (z = pacc->devices; z; z = z->next) {
			if (pci_filter_match(&filter, z)) {
				*val = pci_read_byte(z, reg);
				return 1;
			}
		}
	}

	return 0;
}
#else
static int read_amd_pci_byte(const int *ids, unsigned int nr_ids,
			     unsigned int reg, uint8_t *val)
{
	(void)ids;
	(void)nr_ids;
	(void)reg;
	(void)val;
	return 0;
}
#endif

static int get_main_pll_fid(int *fid)
{
	static const int dev_ids[] = {0x1703};
	uint8_t val = 0;

	if (!read_amd_pci_byte(dev_ids, ARRAY_SIZE(dev_ids), 0xd4, &val))
		return 0;
	*fid = val & 0x3f;
	return 1;
}

/*
 * Family 0x12 odd divisor IDs are not powers of two, so they cannot use
 * the shift at the end of get_cof(). Each scales 100 * (fid + t) by
 * mul / div.
 */
static const struct {
	int did;
	int mul;
	int div;
} fam12_frac_div[] = {
	{1, 2, 3},
	{3, 1, 3},
	{5, 1, 6},
	{7, 1, 12},
};

/* Returns the frequency in MHz, or -1 if it cannot be determined. */
static int get_cof(int family, union msr_pstate pstate)
{
	int did = get_did(family, pstate);
	int fid = pstate.bits.fid;
	int t = 0x10;

	switch (family) {
	case 0x11:
		t = 0x8;
		break;
	case 0x12: {
		size_t i;

		fid = (pstate.val >> 4) & 0x1f;
		for (i = 0; i < ARRAY_SIZE(fam12_frac_div); i++) {
			if (fam12_frac_div[i].did == did)
				return 100 * (fid + t) *
				       fam12_frac_div[i].mul /
				       fam12_frac_div[i].div;
		}
		switch (did) {
		case 0:
			break;
		case 2:
		case 4:
		case 6:
		case 8:
			did /= 2;
			break;
		default:
			printf("Invalid divisor ID: %d\n", did);
			return -1;
		}
		break;
	}
	case 0x14:
		if (did <= 0 || !get_main_pll_fid(&fid))
			return -1;
		return ((fid + 0x10) * 100) * 4 / did;
	default:
		break;
	}

	return (100 * (fid + t)) >> did;
}

/* Zen P-state MSR: CpuFid and CpuDfsId, widened to 12 bits of Fid from Zen 5. */
static int get_zen_cof(struct cpudata *cpu, unsigned long long val)
{
	unsigned int fid, did;

	if (family(cpu) >= 0x1a) {
		fid = val & 0xfff;
		return fid > 0xf ? fid * 5 : 0;
	}

	fid = val & 0xff;
	did = (val >> 8) & 0x3f;
	if (did == 0)
		return 0;
	return 200 * fid / did;
}

/* The NB boost register: bits 1:0 enable boosting, bits 4:2 count the states. */
static int read_boost_reg(uint8_t *val)
{
	static const int dev_ids[] = {0x1204, 0x1404, 0x1604, 0x1704};

	return read_amd_pci_byte(dev_ids, ARRAY_SIZE(dev_ids), 0x15c, val);
}

static void decode_pstates(struct cpudata *cpu, int has_cpb)
{
	int i, psmax, pscur, fam;
	union msr_pstate pstate;
	unsigned long long val;
	int boost_states = 0;

	fam = family(cpu);
	if (fam < 0x10)
		return;

	/* The NB PCI IDs for the boost state count only exist up to family 15h */
	if (has_cpb && fam <= 0x15) {
		uint8_t boost;

		if (read_boost_reg(&boost)) {
			printf("Boosting %s\n", (boost & 3) ? "enabled" : "disabled");
			boost_states = (boost >> 2) & 7;
			printf("Number of boost states: %d\n", boost_states);
		}
	}

	if (!read_msr(cpu->number, MSR_PSTATE_LIMIT, &val)) {
		printf("Something went wrong reading MSR_PSTATE_LIMIT\n");
		return;
	}
	psmax = (val >> 4) & 0x7;

	if (!read_msr(cpu->number, MSR_PSTATE_STATUS, &val)) {
		printf("Something went wrong reading MSR_PSTATE_STATUS\n");
		return;
	}
	pscur = val & 0x7;

	pscur += boost_states;
	psmax += boost_states;
	/* There are eight P-state MSRs */
	if (psmax > 7)
		psmax = 7;
	for (i=0; i<=psmax; i++) {
		int cof, enabled;
		char mhz[16];

		if (!read_msr(cpu->number, MSR_PSTATE + i, &pstate.val)) {
			printf("Something went wrong reading MSR_PSTATE_%d\n",
				i);
			return;
		}
		if (fam >= 0x17) {
			cof = get_zen_cof(cpu, pstate.val);
			enabled = pstate.val >> 63;
		} else {
			cof = get_cof(fam, pstate);
			enabled = pstate.bits.en;
		}
		if (cof < 0)
			snprintf(mhz, sizeof(mhz), "unavailable");
		else
			snprintf(mhz, sizeof(mhz), "%dMHz", cof);
		if (i < boost_states) {
			printf("Pstate-Pb%d: %s (boost state)\n", i, mhz);
		} else if (enabled) {
			/* show information only if pstate is enabled */
			printf("Pstate-P%d:  %s%s\n",
			       i - boost_states, mhz,
			       (i == pscur) ? " (current)"  : "");
		}
	}
	printf("\n");
}

bool has_powernow_msrs(const struct cpudata *cpu)
{
	/* FID or VID scaling, or hardware P-states. */
	return cpu->maxei >= 0x80000007 &&
	       (cpu->apm_edx & ((1 << 1) | (1 << 2) | (1 << 7))) &&
	       (family(cpu) == 6 || family(cpu) >= 0xf) && is_root();
}

/* The current state, which differs between otherwise identical CPUs. */
void decode_powernow_msrs(struct cpudata *cpu)
{
	if (!has_powernow_msrs(cpu))
		return;

	if (family(cpu) == 6)
		decode_fidvid(cpu);
	else if (family(cpu) == 0xf)
		k8_decode_fidvid(cpu);
	else
		decode_pstates(cpu, !!(cpu->apm_edx & (1 << 9)));
}

void decode_powernow(struct cpudata *cpu)
{
	unsigned int edx = cpu->apm_edx;
	unsigned int eax, ebx, ecx;
	unsigned int i;
	bool listed = false;

	if (cpu->maxei < 0x80000007)
		return;

	printf("PowerNOW! Technology information\n");
	printf("Available features:");

	for (i = 0; i < ARRAY_SIZE(cpuid_80000007_edx_flags); i++) {
		const char *desc = cpuid_80000007_edx_flags[i].desc;

		if (desc && (edx & (1U << i))) {
			printf("\n %s", desc);
			listed = true;
		}
	}

	if (!listed)
		printf(" None");

	if (cpu->cpuid_level >= 6) {
		cpuid(cpu->number, 6, &eax, &ebx, &ecx, &edx);
		if (ecx & 1)
			printf("\n Effective Frequency Interface");
	}

	printf("\n\n");
}
