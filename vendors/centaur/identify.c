/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Centaur specific parts.
 */
#include <stdio.h>
#include <x86info.h>
#include <amd.h>
#include "centaur.h"
#include "intel.h"

/* Zhaoxin parts have an extended model, or are family 7. */
static void identify_zhaoxin(struct cpudata *cpu)
{
	switch ((family(cpu) << 8) | model(cpu)) {
	case 0x619:
		add_to_cpuname("Zhaoxin ZXC");
		break;
	case 0x71b:
		add_to_cpuname("Zhaoxin ZXD");
		break;
	case 0x73b:
		add_to_cpuname("Zhaoxin ZXE");
		break;
	case 0x75b:
		add_to_cpuname("Zhaoxin Yongfeng");
		break;
	case 0x76b:
		add_to_cpuname("Zhaoxin KX-7000 (Century Avenue)");
		break;
	default:
		add_to_cpuname("Unknown Zhaoxin CPU");
		break;
	}
}

void identify_centaur(struct cpudata *cpu)
{
	if (cpu->family == 7 || cpu->emodel) {
		identify_zhaoxin(cpu);
		return;
	}

	switch (tuple(cpu) & 0xff0) {
		case 0x540:
			add_to_cpuname("Winchip C6");
			break;
		case 0x580:
			switch (cpu->stepping) {
			case 0 ... 6:
				add_to_cpuname("Winchip 2");
				break;
			case 7 ... 9:
				add_to_cpuname("Winchip 2A");
				break;
			case 0xA ... 0xF:
				add_to_cpuname("Winchip 2B");
				break;
			}
			break;
		case 0x590:
			add_to_cpuname("Winchip 3");
			break;

		/* Family 6 is when VIA bought out Cyrix & Centaur
		 * This is the CyrixIII family. */
		case 0x660:
			add_to_cpuname("VIA Cyrix 3 (Samuel) [C5A]");
				break;
		case 0x670:
				switch (cpu->stepping) {
				case 0 ... 7:
					add_to_cpuname("VIA C3 (Samuel 2) [C5B]");
					break;
				case 8 ... 0xf:
					add_to_cpuname("VIA C3 (Ezra) [C5C]");
					break;
				}
				break;
		/* Ezra-T is much like Ezra but reworked to run in Pentium III Tualatin sockets. */
		case 0x680:	add_to_cpuname("VIA C3 (Ezra-T) [C5M/C5N]");
					break;
		case 0x690:	add_to_cpuname("VIA C3 (Nehemiah) [C5XL]");
					break;
		case 0x6a0:
		case 0x6d0:
			add_to_cpuname("VIA C7/Eden (Esther)");
			break;
		case 0x6f0:
			add_to_cpuname("VIA Nano (Isaiah)");
			break;

		default:
			add_to_cpuname("Unknown VIA CPU");
			break;
	}
}


/* Zhaoxin parts have the Intel-style CPUID leaf 4; older Centaur parts do not. */
static int has_leaf4_caches(struct cpudata *cpu)
{
	unsigned int eax;

	if (cpu->cpuid_level < 4)
		return 0;
	cpuid_count(cpu->number, 4, 0, &eax, NULL, NULL, NULL);
	return (eax & 0x1f) != 0;
}

void show_centaur_cache(FILE *out, struct cpudata *cpu)
{
	unsigned int ebx = 0, ecx = 0, edx = 0;
	bool legacy = cpu->maxei >= 0x80000005;
	int leaf4 = has_leaf4_caches(cpu);

	if (!legacy && !leaf4)
		return;
	if (legacy)
		cpuid(cpu->number, 0x80000005, NULL, &ebx, &ecx, &edx);

	fprintf(out, "Cache info\n");
	if (leaf4) {
		show_leaf4_caches(out, cpu);
	} else {
		print_legacy_cache(out, "L1 Instruction cache", edx >> 24, false,
				   (edx >> 16) & 0xff, (edx >> 8) & 0xff, edx & 0xff);
		print_legacy_cache(out, "L1 Data cache", ecx >> 24, false,
				   (ecx >> 16) & 0xff, (ecx >> 8) & 0xff, ecx & 0xff);
		if (cpu->maxei >= 0x80000006) {
			unsigned int l2;
			unsigned int size_shift = 16, assoc_shift = 12;

			cpuid(cpu->number, 0x80000006, NULL, NULL, &l2, NULL);
			if (cpu->family == 6 && (cpu->model == 7 || cpu->model == 8)) {
				/* C3 reports the size and associativity in different bits. */
				size_shift = 24;
				assoc_shift = 16;
			}
			print_legacy_cache(out, "L2 (on CPU) cache", l2 >> size_shift, true,
					   (l2 >> assoc_shift) & 0xf, (l2 >> 8) & 0xf, l2 & 0xff);
		}
	}

	if (legacy) {
		fprintf(out, "TLB info\n");
		print_legacy_tlb(out, "Instruction TLB:", false, (ebx >> 8) & 0xff, ebx & 0xff);
		print_legacy_tlb(out, "Data TLB:", false, ebx >> 24, (ebx >> 16) & 0xff);
	}
}


void display_centaur_info(struct cpudata *cpu)
{
	if (cpu->maxei == 0)
		return;

	if (cpu->family == 6 && opts.show_msr)
		dump_C3_MSR(cpu);
}
