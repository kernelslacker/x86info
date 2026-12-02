/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Record the MSRs that read_msr() returns while --capture runs the
 *  selected diagnostics, so they can be written out as "MSR" replay lines.
 */

#include <stdio.h>
#include <stdlib.h>
#include <x86info.h>

struct msr_record {
	unsigned int cpu, idx;
	unsigned long long val;
};

static struct msr_record *records;
static unsigned int nr_records;
static bool paused;

/* The APERF/MPERF reads behind the MHz figure are not replayable. */
void capture_msr_pause(bool pause)
{
	paused = pause;
}

void capture_msr_note(unsigned int cpu, unsigned int idx, unsigned long long val)
{
	struct msr_record *tmp;
	unsigned int i;

	if (!opts.capture || paused)
		return;
	for (i = 0; i < nr_records; i++)
		if (records[i].cpu == cpu && records[i].idx == idx)
			return;
	tmp = realloc(records, (nr_records + 1) * sizeof(*records));
	if (!tmp) {
		perror("realloc");
		exit(EXIT_FAILURE);
	}
	records = tmp;
	records[nr_records++] = (struct msr_record){ cpu, idx, val };
}

bool capture_msr_any(void)
{
	return nr_records != 0;
}

void capture_msr_emit(unsigned int cpu)
{
	unsigned int i;

	for (i = 0; i < nr_records; i++)
		if (records[i].cpu == cpu)
			printf("MSR 0x%x: 0x%llx\n", records[i].idx, records[i].val);
}
