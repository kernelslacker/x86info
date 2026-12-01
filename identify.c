/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <stdio.h>
#include <string.h>
#include <x86info.h>
#include <amd.h>
#include <intel.h>
#include <centaur.h>
#include <cyrix.h>

int get_cpu_info_basics(struct cpudata *cpu)
{
	static int unknown_vendor_reported;

	unsigned int maxi, maxei, vendor, vendor_ecx, vendor_edx, address_bits;
	struct cpu_signature sig;
	unsigned int eax;
	int status;

	status = cpuid(cpu->number, 0, &maxi, &vendor, &vendor_ecx, &vendor_edx);
	if (status)
		return status;
	maxi &= 0xffff;		/* The high-order word is non-zero on some Cyrix CPUs */
	cpu->cpuid_level = sane_max_leaf(maxi, 0);

	cpu->vendor = vendor_from_cpuid(vendor, vendor_edx);
	if (cpu->vendor == VENDOR_UNKNOWN && !unknown_vendor_reported) {
		printf("Unknown vendor (%.4s%.4s%.4s)\n",
		       (char *)&vendor, (char *)&vendor_edx, (char *)&vendor_ecx);
		unknown_vendor_reported = 1;
	}

	if (maxi < 1)
		return 0;

	/* Everything that supports cpuid supports these. */
	status = cpuid(cpu->number, 1, &eax, NULL, NULL, NULL);
	if (status)
		return status;
	decode_cpu_signature(eax, cpu->vendor == VENDOR_AMD, &sig);
	cpu->stepping = sig.stepping;
	cpu->model = sig.model;
	cpu->family = sig.family;
	cpu->efamily = sig.efamily;
	cpu->emodel = sig.emodel;

	cpuid(cpu->number, 0x80000000, &maxei, NULL, NULL, NULL);
	cpu->maxei = sane_max_leaf(maxei, 0x80000000);

	cpuid(cpu->number, 0xC0000000, &maxei, NULL, NULL, NULL);
	cpu->maxei2 = sane_max_leaf(maxei, 0xC0000000);

	if (cpu->maxei >= 0x80000008) {
		cpuid(cpu->number, 0x80000008, &address_bits, NULL, NULL, NULL);
		cpu->phyaddr_bits = address_bits & 0xFF;
		cpu->viraddr_bits = (address_bits >> 8) & 0xFF;
	}
	return 0;
}

void cpu_name_append(struct cpudata *cpu, const char *str)
{
	size_t len = strlen(cpu->name);

	if (len < CPU_NAME_LEN - 1)
		snprintf(cpu->name + len, CPU_NAME_LEN - len, "%s", str);
}

static void show_model(struct cpudata *cpu)
{
	size_t len = strlen(cpu->name);

	while (len > 0 && cpu->name[len - 1] == ' ')
		len--;
	if (len)
		printf("CPU Model (x86info's best guess): %.*s\n", (int)len, cpu->name);
	display_model_name(cpu);
}

static void show_intel_header(struct cpudata *cpu)
{
	display_basic_intel_info(cpu);
	show_model(cpu);
}

static void show_amd_header(struct cpudata *cpu)
{
	show_model(cpu);
	display_amd_package(cpu);
}

/* What each vendor provides; vendors without an entry have nothing to run. */
struct vendor_ops {
	void (*identify)(struct cpudata *cpu);
	void (*show_header)(struct cpudata *cpu);
	void (*show_info)(struct cpudata *cpu);
	void (*show_cache)(struct cpudata *cpu);
};

static const struct vendor_ops vendor_ops[] = {
	[VENDOR_AMD] = {
		.identify = identify_amd,
		.show_header = show_amd_header,
		.show_info = display_amd_info,
		.show_cache = decode_amd_cacheinfo,
	},
	[VENDOR_CENTAUR] = {
		.identify = identify_centaur,
		.show_info = display_centaur_info,
		.show_cache = show_centaur_cache,
	},
	[VENDOR_CYRIX] = {
		.identify = identify_cyrix,
		.show_cache = show_cyrix_cache,
	},
	[VENDOR_INTEL] = {
		.identify = identify_intel,
		.show_header = show_intel_header,
		.show_info = display_extended_intel_info,
		.show_cache = show_intel_caches,
	},
	[VENDOR_NATSEMI] = { .identify = identify_misc },
	[VENDOR_RISE] = { .identify = identify_misc },
	[VENDOR_SIS] = { .identify = identify_misc },
};

static const struct vendor_ops *ops_for(const struct cpudata *cpu)
{
	if ((unsigned int)cpu->vendor >= ARRAY_SIZE(vendor_ops))
		return NULL;
	return &vendor_ops[cpu->vendor];
}

void identify(struct cpudata *cpu)
{
	const struct vendor_ops *ops = ops_for(cpu);

	if (ops && ops->identify)
		ops->identify(cpu);
}

void show_cache_info(struct cpudata *cpu)
{
	const struct vendor_ops *ops = ops_for(cpu);

	if (ops && ops->show_cache)
		ops->show_cache(cpu);
}

/* What identifies the CPU model, shared by every core type. */
void show_header(struct cpudata *cpu)
{
	const struct vendor_ops *ops = ops_for(cpu);

	if ((cpu->efamily != 0) || (cpu->emodel != 0))
		printf("Extended Family: %u Extended Model: %u ",
			cpu->efamily, cpu->emodel);
	printf("Family: %u Model: %u Stepping: %u\n",
	       cpu->family, model(cpu), cpu->stepping);
	if (ops && ops->show_header)
		ops->show_header(cpu);
	else
		show_model(cpu);
	printf("\n");
}

void show_info(struct cpudata *cpu, int header)
{
	const struct vendor_ops *ops = ops_for(cpu);

	if (header)
		show_header(cpu);
	if (cpu->core_type)
		printf("Core type: %s\n\n", core_type_name(cpu));

	if (ops && ops->show_info)
		ops->show_info(cpu);
}
