/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  --json output. Bump JSON_SCHEMA_VERSION on any change that removes or
 *  renames a field; adding fields keeps the version.
 */

#include <stdio.h>
#include <stdlib.h>
#include <x86info.h>

#define JSON_SCHEMA_VERSION 1

/* The caller points at a non-ASCII byte in a NUL-terminated string. */
static unsigned int utf8_length(const unsigned char *s)
{
	unsigned int length, i;
	unsigned char lead = s[0], second = s[1];

	if (lead < 0xc2 || lead > 0xf4 || second < 0x80 || second > 0xbf)
		return 0;
	if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second >= 0xa0) ||
	    (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second >= 0x90))
		return 0;

	length = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
	for (i = 2; i < length; i++)
		if (s[i] < 0x80 || s[i] > 0xbf)
			return 0;
	return length;
}

static void json_string(const char *s)
{
	putchar('"');
	while (*s) {
		unsigned char ch = *s;
		unsigned int length;

		if (ch == '"' || ch == '\\')
			printf("\\%c", ch);
		else if (ch < 0x20 || ch == 0x7f)
			printf("\\u%04x", ch);
		else if (ch < 0x80)
			putchar(ch);
		else {
			length = utf8_length((const unsigned char *)s);
			if (length) {
				fwrite(s, 1, length, stdout);
				s += length;
				continue;
			}
			fputs("\\ufffd", stdout);
		}
		s++;
	}
	putchar('"');
}

static void json_cache_value(unsigned int value)
{
	if (value)
		printf("%u", value);
	else
		fputs("null", stdout);
}

static void json_caches(const struct cpudata *cpu)
{
	struct cache_info legacy[MAX_DETERMINISTIC_CACHES];
	const struct cache_info *c = cpu->caches;
	unsigned int n = cpu->nr_caches, i;

	if (!n) {
		n = enum_legacy_caches(cpu, legacy, ARRAY_SIZE(legacy));
		c = legacy;
	}
	printf("      \"caches\": [");
	for (i = 0; i < n; i++) {
		printf("%s\n        { \"level\": %u, \"type\": \"%s\", "
		       "\"size_kb\": %llu, \"ways\": ",
		       i ? "," : "", c[i].level, cache_type_name(c[i].type), c[i].kb);
		json_cache_value(c[i].ways);
		printf(", \"line_size\": ");
		json_cache_value(c[i].line);
		printf(", \"shared_by_threads\": ");
		json_cache_value(c[i].sharing);
		printf(" }");
	}
	printf("%s]", n ? "\n      " : "");
}

static void json_cache_group(const struct cache_info *cache, const unsigned int *ids,
			     unsigned int n, void *arg)
{
	bool *started = arg;
	unsigned int i;

	if (!*started) {
		printf(",\n  \"cache_groups\": [");
		*started = true;
	} else {
		putchar(',');
	}
	printf("\n    { \"level\": %u, \"type\": \"%s\", \"size_kb\": %llu, \"cpus\": [",
	       cache->level, cache_type_name(cache->type), cache->kb);
	for (i = 0; i < n; i++)
		printf("%s%u", i ? ", " : "", ids[i]);
	printf("] }");
}

/* cpus/n are given for the top-level summary only. */
static void json_isa_level(const struct cpudata *cpu, const struct cpudata *cpus,
			   unsigned int n, bool have_xcr0)
{
	bool opened = false;
	unsigned int i;
	const char *level = isa_level_name(cpu->isa.level);

	printf("{ \"highest_verified\": ");
	if (level)
		json_string(level);
	else
		fputs("null", stdout);
	if (cpu->isa.blocker) {
		printf(", \"next_level\": ");
		json_string(isa_level_name(cpu->isa.level + 1));
		printf(", \"blocker\": ");
		json_string(cpu->isa.blocker);
		if (cpus)
			printf(", \"limiting_cpu\": %u", cpu->number);
	}
	for (i = 0; i < n; i++) {
		if (!isa_skipped(&cpus[i], have_xcr0))
			continue;
		printf("%s%u", opened ? ", " : ", \"skipped_cpus\": [",
		       cpus[i].number);
		opened = true;
	}
	if (opened)
		putchar(']');
	printf(" }");
}

static void json_cpu(const struct cpudata *cpu)
{
	struct flag_list flags = collect_feature_flags(cpu);
	size_t i;

	printf("    {\n      \"cpu\": %u,\n      \"vendor_id\": ", cpu->number);
	json_string(cpu->vendor_id);
	printf(",\n      \"family\": %u,\n      \"model\": %u,\n"
	       "      \"stepping\": %u,\n      \"name\": ",
	       cpu->efamily + cpu->family, model(cpu), cpu->stepping);
	json_string(cpu->name);
	if (cpu->brand_string[0]) {
		printf(",\n      \"brand\": ");
		json_string(cpu->brand_string);
	}
	if (cpu->maxei >= 0x80000008)
		printf(",\n      \"phys_addr_bits\": %u,\n      \"virt_addr_bits\": %u",
		       cpu->phyaddr_bits, cpu->viraddr_bits);
	if (cpu->microcode)
		printf(",\n      \"microcode\": \"0x%llx\"", cpu->microcode);
	if (cpu->hypervisor_vendor[0]) {
		printf(",\n      \"hypervisor\": ");
		json_string(cpu->hypervisor_vendor);
	}
	if (cpu->core_type) {
		printf(",\n      \"core_type\": ");
		json_string(core_type_name(cpu));
	}
	if (cpu->topology != TOPOLOGY_NONE)
		printf(",\n      \"topology\": { \"package\": %u, \"core\": %u }",
		       cpu->phys_proc_id, cpu->cpu_core_id);
	if (opts.show_isa_level) {
		printf(",\n      \"isa_level\": ");
		json_isa_level(cpu, NULL, 0, false);
	}
	printf(",\n      \"features\": [");
	for (i = 0; i < flags.count; i++) {
		printf("%s", i ? ", " : "");
		json_string(flags.entries[i].name);
	}
	printf("],\n");
	json_caches(cpu);
	printf("\n    }");
	free_flag_list(&flags);
}

void print_json(const struct cpudata *cpus, unsigned int n, bool partial)
{
	unsigned int i;
	bool groups = false;

	printf("{\n  \"schema_version\": %d,\n  \"x86info_version\": ",
	       JSON_SCHEMA_VERSION);
	json_string(__stringify(VERSION));
	printf(",\n  \"partial\": %s,\n  \"threads\": %u", partial ? "true" : "false", n);
	if (opts.show_isa_level) {
		bool have_xcr0 = isa_have_xcr0(cpus, n);

		printf(",\n  \"isa_level\": ");
		json_isa_level(isa_limiting_cpu(cpus, n, have_xcr0), cpus, n,
			       have_xcr0);
	}
	if (have_topology(cpus, n)) {
		unsigned int sockets, cores;

		topology_counts(cpus, n, &sockets, &cores);
		printf(",\n  \"sockets\": %u,\n  \"cores\": %u", sockets, cores);
	}
	for_each_cache_group(cpus, n, json_cache_group, &groups);
	if (groups)
		printf("\n  ]");
	printf(",\n  \"cpus\": [\n");
	for (i = 0; i < n; i++) {
		json_cpu(&cpus[i]);
		printf("%s\n", i + 1 < n ? "," : "");
	}
	printf("  ]\n}\n");
}
