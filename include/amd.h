#pragma once

/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  AMD specific prototypes.
 */

#include <x86info.h>

void decode_athlon_machine_check(const struct cpudata *cpu);
void dump_athlon_MSR(struct cpudata *cpu);
void dump_k6_MSR (struct cpudata *cpu);
void decode_powernow (struct cpudata *cpu);
bool has_powernow_msrs(const struct cpudata *cpu);
void decode_powernow_msrs(struct cpudata *cpu);
void show_amd_msr_diagnostics(struct cpudata *cpu, bool labelled);
void dump_PSB(unsigned int signature, unsigned int maxfid, unsigned int startvid);
int decode_psb(unsigned int signature, unsigned int maxfid, unsigned int startvid,
	       const char *rom, size_t len, unsigned long base);

void identify_amd(struct cpudata *cpu);
void display_amd_info(struct cpudata *cpu);
void display_amd_cpuid_extras(const struct cpudata *cpu, FILE *out);
void display_amd_package(struct cpudata *cpu);
void decode_amd_cacheinfo(FILE *out, struct cpudata *cpu);

void legacy_l2_fields(const struct cpudata *cpu, unsigned int ecx,
		      unsigned int *kb, unsigned int *assoc);
void print_legacy_tlb(FILE *out, const char *label, bool encoded_assoc,
		      unsigned int assoc, unsigned int entries);
void print_legacy_cache(FILE *out, const char *label, unsigned int size_kb,
			bool encoded_assoc, unsigned int assoc,
			unsigned int lines_per_tag, unsigned int line_size);

void fix_amd_model_name(struct cpudata *cpu, char *cp, size_t len);

#define MSR_CLKCTL	0xc001001b

/* CPUID 0x80000001 ECX. */
#define AMD_ECX_TOPOEXT (1U << 22)

unsigned int enum_legacy_extended_caches(const struct cpudata *cpu,
					 struct cache_info *c, unsigned int max);
