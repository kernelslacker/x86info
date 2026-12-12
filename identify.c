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

/* CPUID.1:ECX[31] says the hypervisor range is available. */
static int get_hypervisor_info(struct cpudata *cpu, unsigned int ecx)
{
	unsigned int max, regs[3];
	char vendor[sizeof(cpu->hypervisor_vendor)] = { 0 };
	size_t i, len;
	int status;

	if (!(ecx & (1u << 31)))
		return 0;
	status = cpuid(cpu->number, CPUID_HYPERVISOR_BASE, &max, &regs[0],
		       &regs[1], &regs[2]);
	if (status)
		return status;

	memcpy(vendor, regs, sizeof(regs));
	/* Older KVM reports zero here but still implements the feature leaf. */
	if (!max && !memcmp(vendor, CPUID_KVM_SIGNATURE "\0\0", sizeof(regs)))
		max = CPUID_HYPERVISOR_BASE + 1;
	max = sane_max_leaf(max, CPUID_HYPERVISOR_BASE);
	if (!max)
		return 0;
	cpu->hypervisor_max_leaf = max;

	len = strlen(vendor);
	while (len && vendor[len - 1] == ' ')
		vendor[--len] = '\0';
	if (!len)
		return 0;
	for (i = 0; i < len; i++)
		if (vendor[i] < ' ' || vendor[i] > '~')
			return 0;

	memcpy(cpu->hypervisor_vendor, vendor, len + 1);
	return 0;
}

/* CPUID vendor identifiers are printable ASCII. */
static void sanitize_vendor_id(char *vendor)
{
	for (; *vendor; vendor++) {
		unsigned char ch = *vendor;

		if (ch < ' ' || ch > '~')
			*vendor = '?';
	}
}

int get_cpu_info_basics(struct cpudata *cpu)
{
	static int unknown_vendor_reported;

	unsigned int maxi, maxei, vendor, vendor_ecx, vendor_edx, address_bits;
	struct cpu_signature sig;
	int status;

	status = cpuid(cpu->number, 0, &maxi, &vendor, &vendor_ecx, &vendor_edx);
	if (status)
		return status;
	maxi &= 0xffff;		/* The high-order word is non-zero on some Cyrix CPUs */
	cpu->cpuid_level = sane_max_leaf(maxi, 0);

	memcpy(cpu->vendor_id, &vendor, 4);
	memcpy(cpu->vendor_id + 4, &vendor_edx, 4);
	memcpy(cpu->vendor_id + 8, &vendor_ecx, 4);
	cpu->vendor_id[12] = '\0';
	sanitize_vendor_id(cpu->vendor_id);
	cpu->vendor = vendor_from_cpuid(vendor, vendor_edx, vendor_ecx);
	if (cpu->vendor == VENDOR_UNKNOWN && !unknown_vendor_reported) {
		fprintf(opts.json || opts.capture ? stderr : stdout, "Unknown vendor (%s)\n",
		       cpu->vendor_id);
		unknown_vendor_reported = 1;
	}

	if (maxi < 1)
		return 0;

	/* Everything that supports cpuid supports these. */
	status = cpuid(cpu->number, 1, &cpu->leaf1_eax, &cpu->leaf1_ebx,
		       &cpu->leaf1_ecx, &cpu->leaf1_edx);
	if (status)
		return status;
	decode_cpu_signature(cpu->leaf1_eax, cpu->vendor == VENDOR_AMD, &sig);
	cpu->stepping = sig.stepping;
	cpu->model = sig.model;
	cpu->family = sig.family;
	cpu->efamily = sig.efamily;
	cpu->emodel = sig.emodel;
	/* A failed probe would silently drop the whole range. */
	status = get_hypervisor_info(cpu, cpu->leaf1_ecx);
	if (status)
		return status;

	status = cpuid(cpu->number, 0x80000000, &maxei, NULL, NULL, NULL);
	if (status)
		return status;
	cpu->maxei = sane_max_leaf(maxei, 0x80000000);

	status = cpuid(cpu->number, 0xC0000000, &maxei, NULL, NULL, NULL);
	if (status)
		return status;
	cpu->maxei2 = sane_max_leaf(maxei, 0xC0000000);

	if (cpu->vendor == VENDOR_TRANSMETA) {
		status = cpuid(cpu->number, CPUID_TRANSMETA_BASE, &maxei,
			       NULL, NULL, NULL);
		if (status)
			return status;
		cpu->transmeta_max_leaf = sane_max_leaf(maxei, CPUID_TRANSMETA_BASE);
	}

	if (cpu->maxei >= 0x80000008) {
		status = cpuid(cpu->number, 0x80000008, &address_bits,
			       NULL, NULL, NULL);
		if (status)
			return status;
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
	if (cpu->name[0])
		printf("CPU Model (x86info's best guess): %s\n", cpu->name);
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
	void (*show_cache)(FILE *out, struct cpudata *cpu);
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
	size_t len;

	if (ops && ops->identify)
		ops->identify(cpu);

	len = strlen(cpu->name);
	while (len > 0 && cpu->name[len - 1] == ' ')
		cpu->name[--len] = '\0';
	get_brand_string(cpu);
}

void show_cache_info(FILE *out, struct cpudata *cpu)
{
	const struct vendor_ops *ops = ops_for(cpu);

	if (ops && ops->show_cache)
		ops->show_cache(out, cpu);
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
	if (cpu->hypervisor_vendor[0])
		printf("Hypervisor vendor: %s\n", cpu->hypervisor_vendor);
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
