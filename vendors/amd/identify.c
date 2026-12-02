/*
 *  (C) 2001 Dave Jones.
 *
 *  Copyright (C) 2007 Advanced Micro Devices, Inc.
 *                     Andreas Herrmann <andreas.herrmann3@amd.com>
 *
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  AMD-specific information
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>
#include <x86info.h>
#include <amd.h>
#include "amd-revision.h"

static void set_k8_name(const struct k8_rev *r, struct cpudata *c)
{
	unsigned int i, id, cont;

	c->name[0] = 0;
	if (!r) {
		cpu_name_append(c, "Unknown CPU");
		return;
	}

	cont = 0;
	for (i = 0; i < ARRAY_SIZE(k8_names); i++) {
		const char *p;

		p = NULL;
		id = 1<<i;
		if (r->nameid & id)
			p = get_k8_name(id);
		if (p) {
			if (cont)
				cpu_name_append(c, "/");
			else
				cont = 1;
			cpu_name_append(c, p);
		}
	}
	cpu_name_append(c, " (");
	cpu_name_append(c, r->rev);
	cpu_name_append(c, ")");
}

static void set_k8_revinfo(int id, struct cpudata *c)
{
	size_t i;
	const struct k8_rev *r;

	r = NULL;
	for (i = 0; i < ARRAY_SIZE(k8_revisions); i++) {
		if (k8_revisions[i].eax == id) {
			r = &k8_revisions[i];
			break;
		}
	}

	set_k8_name(r, c);
	c->connector = r ? r->socketid : CONN_UNKNOWN;
}


static void set_fam10h_name(const struct fam10h_rev *r, struct cpudata *c)
{
	if (!r) {
		snprintf(c->name, CPU_NAME_LEN, "Unknown CPU");
		return;
	}

	snprintf(c->name, CPU_NAME_LEN,
		 "Phenom/Athlon/Sempron/Turion (II)/Opteron (%s)",
		 r->rev);
}

/* Socket by package ID (CPUID 0x80000001 EBX[31:28]). */
static const enum connector fam10h_connectors[] = {
	CONN_SOCKET_F_R2, CONN_SOCKET_AM3, CONN_SOCKET_S1G3,
	CONN_SOCKET_G34, CONN_SOCKET_ASB2, CONN_SOCKET_C32,
};

static const enum connector fam15h_early_connectors[] = {
	CONN_SOCKET_FP2, CONN_SOCKET_FS1r2, CONN_SOCKET_FM2,
};

static const enum connector fam12h_connectors[] = {
	CONN_SOCKET_FP1, CONN_SOCKET_FS1, CONN_SOCKET_FM1,
};

static const enum connector fam14h_connectors[] = {
	CONN_SOCKET_FT1,
};

static void set_connector(struct cpudata *c)
{
	const enum connector *table = NULL;
	unsigned int eax, ebx, ecx, edx;
	unsigned int pkg_id, n = 0;

	if (family(c) == 0x11) {
		c->connector = CONN_SOCKET_S1G2;
		return;
	}

	cpuid(c->number, 0x80000001, &eax, &ebx, &ecx, &edx);
	pkg_id = (ebx >> 28) & 0xf;

	if ((family(c) == 0x10) ||
	    ((family(c) == 0x15) && (model(c) <= 0xf))) {
		table = fam10h_connectors;
		n = ARRAY_SIZE(fam10h_connectors);
	} else if ((family(c) == 0x15) && (model(c) <= 0x1f)) {
		table = fam15h_early_connectors;
		n = ARRAY_SIZE(fam15h_early_connectors);
	} else if (family(c) == 0x12) {
		table = fam12h_connectors;
		n = ARRAY_SIZE(fam12h_connectors);
	} else if (family(c) == 0x14) {
		table = fam14h_connectors;
		n = ARRAY_SIZE(fam14h_connectors);
	}

	if (table)
		c->connector = pkg_id < n ? table[pkg_id] : CONN_UNKNOWN;
}

static void set_fam10h_revinfo(int id, struct cpudata *c)
{
	size_t i;
	const struct fam10h_rev *r = NULL;

	for (i = 0; i < ARRAY_SIZE(fam10h_revisions); i++) {
		if (fam10h_revisions[i].eax == id) {
			r = &fam10h_revisions[i];
			break;
		}
	}
	set_fam10h_name(r, c);
	set_connector(c);
}

/* Families whose revision name is a lookup in an amd-revision.h table. */
static const struct {
	unsigned int family;
	const char *prefix;
	const char *(*lookup)(int id);
} listed_families[] = {
	{ 0x11, "AMD Turion X2 Ultra Dual-Core", get_fam11h_revision_name },
	{ 0x12, "AMD A/E2-Series Processor", get_fam12h_revision_name },
	{ 0x14, "AMD C/E/G-Series Processor", get_fam14h_revision_name },
};

static void set_listed_revinfo(int id, struct cpudata *c)
{
	unsigned int i;

	snprintf(c->name, CPU_NAME_LEN, "Unknown CPU");
	for (i = 0; i < ARRAY_SIZE(listed_families); i++) {
		const char *p;

		if (listed_families[i].family != family(c))
			continue;
		p = listed_families[i].lookup(id);
		if (p)
			snprintf(c->name, CPU_NAME_LEN, "%s (%s)",
				 listed_families[i].prefix, p);
		break;
	}

	set_connector(c);
}

static void set_fam15h_revinfo(int id, struct cpudata *cpu)
{
	const char *revision = get_fam15h_revision_name(id);
	const char *name;

	if (revision) {
		snprintf(cpu->name, CPU_NAME_LEN, "AMD FX Series Processor (%s)", revision);
	} else {
		switch (model(cpu)) {
		case 0x00 ... 0x0f:
			name = "AMD Family 15h Processor (Bulldozer/Piledriver)";
			break;
		case 0x10 ... 0x1f:
			name = "AMD APU (Trinity/Richland)";
			break;
		case 0x30 ... 0x3f:
			name = "AMD APU (Kaveri/Godavari)";
			break;
		case 0x60 ... 0x6f:
			name = "AMD APU (Carrizo/Bristol Ridge)";
			break;
		case 0x70 ... 0x7f:
			name = "AMD APU (Stoney Ridge)";
			break;
		default:
			name = "AMD Family 15h Processor";
			break;
		}
		add_to_cpuname(name);
	}
	set_connector(cpu);
}

static void set_fam16h_revinfo(struct cpudata *c)
{
	if (model(c) <= 0x0f)
		snprintf(c->name, CPU_NAME_LEN, "AMD Jaguar APU (Kabini/Temash)");
	else if (model(c) >= 0x30 && model(c) <= 0x3f)
		snprintf(c->name, CPU_NAME_LEN, "AMD Puma APU (Beema/Mullins)");
	else
		snprintf(c->name, CPU_NAME_LEN, "AMD Family 16h Processor");
}

/* Zen die names, keyed on the full model (stepping ignored). */
struct zen_die {
	unsigned int lo, hi;
	const char *name;
};

static const struct zen_die fam17h_dies[] = {
	{0x00, 0x0f, "Zeppelin"},
	{0x10, 0x1f, "Raven Ridge"},
	{0x20, 0x2f, "Dali"},
	{0x30, 0x3f, "Rome"},
	{0x40, 0x4f, "Zen2"},
	{0x50, 0x5f, "Zen1"},
	{0x60, 0x67, "Renoir"},
	{0x68, 0x68, "Lucienne"},
	{0x69, 0x6f, "Renoir"},
	{0x70, 0x7f, "Matisse"},
	{0x90, 0x9f, "Van Gogh"},
	{0xa0, 0xaf, "Mendocino"},
};

static const struct zen_die fam19h_dies[] = {
	{0x00, 0x0f, "Milan"},
	{0x10, 0x1f, "Genoa"},
	{0x20, 0x2f, "Vermeer"},
	{0x30, 0x3f, "Zen3"},
	{0x40, 0x4f, "Rembrandt"},
	{0x50, 0x5f, "Cezanne"},
	{0x60, 0x6f, "Raphael"},
	{0x70, 0x7f, "Phoenix"},
	{0x80, 0x8f, "Zen4"},
	{0x90, 0x9f, "Zen4 HBM3 APU"},
	{0xa0, 0xaf, "Bergamo/Siena"},
};

static const struct zen_die fam1ah_dies[] = {
	{0x00, 0x1f, "Turin"},
	{0x20, 0x2f, "Strix Point/Gorgon Point"},
	{0x40, 0x4f, "Granite Ridge"},
	{0x50, 0x5f, "Zen6"},
	{0x60, 0x6f, "Krackan Point"},
	{0x70, 0x7f, "Strix Halo"},
	{0x80, 0xaf, "Zen6"},
	{0xc0, 0xcf, "Zen6"},
	{0xd0, 0xd7, "Zen5"},
	{0xd8, 0xef, "Zen6"},
};

static void set_zen_revinfo(const char *series, const struct zen_die *dies,
			    unsigned int ndies, int id, struct cpudata *c)
{
	unsigned int i;

	for (i = 0; i < ndies; i++) {
		if (model(c) >= dies[i].lo && model(c) <= dies[i].hi) {
			snprintf(c->name, CPU_NAME_LEN,
				 "AMD %s Series Processor (%s)", series,
				 dies[i].name);
			return;
		}
	}
	snprintf(c->name, CPU_NAME_LEN, "Unknown CPU 0x%x", (unsigned)id);
}

/*
 * Returns the L2 cache size in KiB to distinguish Duron from Athlon.
 * Assumes 0x80000006 is valid.
 */
static unsigned int getL2size(unsigned int cpunum)
{
	unsigned int eax, ebx, ecx, edx;
	cpuid(cpunum, 0x80000006, &eax, &ebx, &ecx, &edx);
	return (ecx >> 16);
}


static int is_mobile(struct cpudata *cpu)
{
	return (cpu->apm_edx & (1 << 1 | 1 << 2)) != 0;
}


static void determine_xp_mp(struct cpudata *cpu)
{
	unsigned int eax, ebx, ecx, edx;

	/* There are no mobile MPs. */
	if (is_mobile(cpu)) {
		add_to_cpuname("XP");
		return;
	}

	cpuid(cpu->number, 0x80000001, &eax, &ebx, &ecx, &edx);
	if ((edx & (1 << 19)) == 0) {
		add_to_cpuname("XP");
	} else {
		add_to_cpuname("MP");
	}
}


static void add_k6_2_core(struct cpudata *cpu)
{
	if (cpu->stepping >= 8)
		add_to_cpuname(" (CXT core)");
}

static void identify_palomino(struct cpudata *cpu)
{
	if (is_mobile(cpu)) {
		add_to_cpuname("Mobile Athlon 4");
	} else if (getL2size(cpu->number) < 256) {
		add_to_cpuname("Duron (Morgan)");
	} else {
		add_to_cpuname("Athlon ");
		determine_xp_mp(cpu);
		add_to_cpuname(" (Palomino)");
	}
}

static void identify_morgan(struct cpudata *cpu)
{
	if (is_mobile(cpu))
		add_to_cpuname("Mobile ");
	add_to_cpuname("Duron (Morgan core)");
}

static void identify_thoroughbred(struct cpudata *cpu)
{
	if (is_mobile(cpu))
		add_to_cpuname("Mobile ");
	if (getL2size(cpu->number) < 256)
		add_to_cpuname("Duron");
	else {
		add_to_cpuname("Athlon ");
		determine_xp_mp(cpu);
	}
	add_to_cpuname(" (Thoroughbred)");
}

static void identify_barton(struct cpudata *cpu)
{
	if (is_mobile(cpu))
		add_to_cpuname("Mobile ");
	add_to_cpuname("Athlon ");
	determine_xp_mp(cpu);
	add_to_cpuname(" (Barton)");
}

struct legacy_amd_cpu {
	unsigned int tuple;
	enum connector connector;
	const char *name;
	const char * const *steppings;
	void (*identify)(struct cpudata *cpu);
};

#define STEPPINGS(...) (const char * const [16]){ __VA_ARGS__ }

static const struct legacy_amd_cpu legacy_cpus[] = {
	{ .tuple = 0x430, .connector = CONN_SOCKET_3, .name = "Am486DX2-WT" },
	{ .tuple = 0x470, .connector = CONN_SOCKET_3, .name = "Am486DX2-WB" },
	{ .tuple = 0x480, .connector = CONN_SOCKET_3, .name = "Am486DX4-WT / Am5x86-WT" },
	{ .tuple = 0x490, .connector = CONN_SOCKET_3, .name = "Am486DX4-WB / Am5x86-WB" },
	{ .tuple = 0x4a0, .connector = CONN_SOCKET_3, .name = "Elan SC400" },
	{ .tuple = 0x4e0, .connector = CONN_SOCKET_3, .name = "Am5x86-WT" },
	{ .tuple = 0x4f0, .connector = CONN_SOCKET_3, .name = "Am5x86-WB" },
	{ .tuple = 0x500, .connector = CONN_SOCKET_5_7, .name = "SSA5 (PR75/PR90/PR100)" },
	{ .tuple = 0x510, .connector = CONN_SOCKET_5_7, .name = "K5 (PR120/PR133)" },
	{ .tuple = 0x520, .connector = CONN_SOCKET_5_7, .name = "K5 (PR166)" },
	{ .tuple = 0x530, .connector = CONN_SOCKET_5_7, .name = "K5 (PR200)" },
	{ .tuple = 0x560, .connector = CONN_SOCKET_7, .name = "K6 (0.30 um)" },
	{ .tuple = 0x570, .connector = CONN_SOCKET_7, .name = "K6 (0.25 um)" },
	{ .tuple = 0x580, .connector = CONN_SUPER_SOCKET_7, .name = "K6-2", .identify = add_k6_2_core },
	{ .tuple = 0x590, .connector = CONN_SUPER_SOCKET_7, .name = "K6-III" },
	{ .tuple = 0x5a0, .connector = CONN_UNKNOWN, .name = "AMD Geode LX" },
	{ .tuple = 0x5c0, .connector = CONN_SUPER_SOCKET_7, .name = "K6-2+ (0.18um)" },
	{ .tuple = 0x5d0, .connector = CONN_SUPER_SOCKET_7, .name = "K6-3+ (0.18um)" },
	{ .tuple = 0x600, .connector = CONN_SLOT_A, .name = "K7 ES" },
	{ .tuple = 0x610, .connector = CONN_SLOT_A, .name = "Athlon (0.25um)",
	  .steppings = STEPPINGS([1] = "C1", [2] = "C2") },
	{ .tuple = 0x620, .connector = CONN_SLOT_A, .name = "Athlon (0.18um)",
	  .steppings = STEPPINGS([1] = "A1", [2] = "A2") },
	{ .tuple = 0x630, .connector = CONN_SOCKET_A, .name = "Duron (spitfire)",
	  .steppings = STEPPINGS([0] = "A0", [1] = "A2") },
	{ .tuple = 0x640, .connector = CONN_SOCKET_A, .name = "Athlon (Thunderbird)",
	  .steppings = STEPPINGS([0] = "A1", [1] = "A2", [2] = "A4-A8", [3] = "A9") },
	{ .tuple = 0x660, .connector = CONN_SOCKET_A,
	  .steppings = STEPPINGS([0] = "A0-A1", [1] = "A2"),
	  .identify = identify_palomino },
	{ .tuple = 0x670, .connector = CONN_SOCKET_A,
	  .steppings = STEPPINGS([0] = "A0", [1] = "A1"),
	  .identify = identify_morgan },
	{ .tuple = 0x680, .connector = CONN_SOCKET_A,
	  .steppings = STEPPINGS([0] = "A0", [1] = "B0"),
	  .identify = identify_thoroughbred },
	{ .tuple = 0x6a0, .connector = CONN_SOCKET_A, .identify = identify_barton },
};

static void identify_legacy_amd(struct cpudata *cpu)
{
	unsigned int i, key = tuple(cpu) & 0xff0;

	for (i = 0; i < ARRAY_SIZE(legacy_cpus); i++) {
		const struct legacy_amd_cpu *m = &legacy_cpus[i];
		const char *stepping;

		if (m->tuple != key)
			continue;
		cpu->connector = m->connector;
		if (m->name)
			add_to_cpuname(m->name);
		if (m->identify)
			m->identify(cpu);
		stepping = m->steppings ? m->steppings[cpu->stepping] : NULL;
		if (stepping) {
			add_to_cpuname(" [");
			add_to_cpuname(stepping);
			add_to_cpuname("]");
		}
		return;
	}

	if (cpu->family == 4)
		cpu->connector = CONN_SOCKET_3;
	add_to_cpuname("Unknown CPU");
}

void identify_amd(struct cpudata *cpu)
{
	unsigned int eax, ebx, ecx, edx;

	if (cpu->cpuid_level < 1)
		return;

	cpuid(cpu->number, 0x00000001, &eax, &ebx, &ecx, &edx);
	if (family(cpu) >= 0xf) {
		switch (family(cpu)) {
		case 0xf:
			set_k8_revinfo(eax, cpu);
			break;
		case 0x10:
			set_fam10h_revinfo(eax, cpu);
			break;
		case 0x11:
		case 0x12:
		case 0x14:
			set_listed_revinfo(eax, cpu);
			break;
		case 0x15:
			set_fam15h_revinfo(eax, cpu);
			break;
		case 0x16:
			set_fam16h_revinfo(cpu);
			break;
		case 0x17:
			set_zen_revinfo("Zen/Zen+/Zen2", fam17h_dies,
					ARRAY_SIZE(fam17h_dies), eax, cpu);
			break;
		case 0x18:
			snprintf(cpu->name, CPU_NAME_LEN, "Hygon Dhyana");
			break;
		case 0x19:
			set_zen_revinfo("Zen3/Zen3+/Zen4", fam19h_dies,
					ARRAY_SIZE(fam19h_dies), eax, cpu);
			break;
		case 0x1a:
			set_zen_revinfo("Zen5/Zen6", fam1ah_dies,
					ARRAY_SIZE(fam1ah_dies), eax, cpu);
			break;
		default:
			snprintf(cpu->name, CPU_NAME_LEN,
				 "Unknown CPU family: 0x%x", family(cpu));
			break;
		}

		return;
	}

	identify_legacy_amd(cpu);
}

/* CPUID 0x8000000A EDX */
static const char *svm_features[32] = {
	"np", "lbrVirt", "SVMLock", "NRIPSave",
	"TscRateMsr", "VmcbClean", "FlushByAsid", "DecodeAssists",
	NULL, NULL, "PauseFilter", NULL,
	"PauseFilterThreshold", "AVIC", NULL, "V_VMSAVE_VMLOAD",
	"vGIF", "GMET", "x2AVIC", "SSSCheck",
	"SpecCtrl", "ROGPT", NULL, "HostMCEOverride",
	"TLBSyncIntercept", "VNMI", "IBSVirt", "ExtLvtOffsetFaultChange",
	"SvmeAddrChk", "BusLockThreshold", "IdleHltIntercept", NULL,
};

/* CPUID based extras, shown with the feature flags. */
void display_amd_cpuid_extras(const struct cpudata *cpu, FILE *out)
{
	unsigned int eax, ebx, ecx, edx, i;

	if (cpu->cpuid_level >= 0x05) {
		cpuid (cpu->number, 0x05, &eax, &ebx, &ecx, NULL);
		fprintf(out, "Monitor/Mwait: min/max line size %u/%u%s%s\n",
		       eax & 0xffff, ebx & 0xffff,
		       (ecx & 0x2) ? ", interrupt break event" : "",
		       (ecx & 0x1) ? ", enumeration extension" : "");
	}

	if (cpu->maxei >= 0x8000000a) {
		cpuid (cpu->number, 0x8000000a, &eax, &ebx, &ecx, &edx);
		fprintf(out, "SVM: revision %u, %u ASIDs", eax & 0xff, ebx);
		if (ecx & (1U << 4))
			fprintf(out, ", PML");
		for (i = 0; i < 32; i++)
			if ((edx & (1u << i)) && svm_features[i])
				fprintf(out, ", %s", svm_features[i]);
		fprintf(out, "\n");
	}

	if (cpu->maxei >= 0x8000001f) {
		cpuid(cpu->number, 0x8000001f, &eax, &ebx, &ecx, &edx);
		if ((eax & 0x3) && ebx)
			fprintf(out, "Memory encryption: C-bit %u, %u bits of physical address reduction, %u VMPLs, %u guests, min SEV ASID %u\n",
			       ebx & 0x3f, (ebx >> 6) & 0x3f, (ebx >> 12) & 0xf,
			       ecx, edx);
	}

	if (cpu->maxei >= 0x80000021) {
		cpuid(cpu->number, 0x80000021, NULL, &ebx, NULL, NULL);
		if (ebx)
			fprintf(out, "Microcode patch size: %u bytes, return address predictor size: %u entries\n",
			       (ebx & 0xffff) * 16, (ebx >> 16) & 0xff);
	}

	if (cpu->maxei >= 0x80000022) {
		cpuid_count(cpu->number, 0x80000022, 0, &eax, &ebx, &ecx, NULL);
		if (eax & 1)
			fprintf(out, "PerfMonV2: %u core, %u northbridge, %u UMC counters, LBR stack %u entries, active UMCs %#x\n",
			       ebx & 0xf, (ebx >> 10) & 0x3f, (ebx >> 16) & 0xff,
			       (ebx >> 4) & 0x3f, ecx);
	}
}

void display_amd_info(struct cpudata *cpu)
{
	if (opts.show_msr) {
		if (cpu->family == 5)
			dump_k6_MSR(cpu);
		if (cpu->family == 6)
			dump_athlon_MSR(cpu);
		if (cpu->family >= 0xf)
			printf("MSR dump not supported for this family.\n");
	}

	if (opts.show_machine_check)
		decode_athlon_machine_check(cpu->number, family(cpu));

	display_microcode(cpu);

	if (want_powernow())
		decode_powernow(cpu);

	if (opts.show_bugs)
		show_amd_bugs(cpu);
}

/* How much of the package is implemented; the same for every core type. */
void display_amd_package(struct cpudata *cpu)
{
	struct amd_threads t;

	if (!amd_thread_info(cpu, &t) || t.possible <= 1)
		return;

	/* NC counts logical processors from Zen onwards */
	if (family(cpu) >= 0x17) {
		printf("The physical package has %u of %u "
		       "possible threads implemented", t.threads, t.possible);
		if (t.topoext)
			printf(" (%u core%s)", t.threads / t.per_core,
			       t.threads / t.per_core == 1 ? "" : "s");
		printf(".\n");
	} else {
		printf("The physical package has %u of %u "
		       "possible cores implemented.\n", t.threads, t.possible);
	}
}
