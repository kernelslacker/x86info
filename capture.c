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
	size_t sequence;
};

static struct msr_record *records;
static size_t nr_records, capacity;
static bool paused;

/* The APERF/MPERF reads behind the MHz figure are not replayable. */
void capture_msr_pause(bool pause)
{
	paused = pause;
}

static int record_cmp(const void *a, const void *b)
{
	const struct msr_record *x = a, *y = b;

	if (x->cpu != y->cpu)
		return x->cpu < y->cpu ? -1 : 1;
	if (x->idx != y->idx)
		return x->idx < y->idx ? -1 : 1;
	if (x->sequence != y->sequence)
		return x->sequence < y->sequence ? -1 : 1;
	return 0;
}

void capture_msr_note(unsigned int cpu, unsigned int idx, unsigned long long val)
{
	if (!opts.capture || paused)
		return;
	if (nr_records == capacity) {
		capacity = capacity ? capacity * 2 : 32;
		records = xrealloc(records, capacity, sizeof(*records));
	}
	records[nr_records] = (struct msr_record){ cpu, idx, val, nr_records };
	nr_records++;
}

void capture_msr_sort(void)
{
	if (nr_records)
		qsort(records, nr_records, sizeof(*records), record_cmp);
}

bool capture_msr_any(void)
{
	return nr_records != 0;
}

void capture_msr_emit(unsigned int cpu)
{
	size_t lo = 0, hi = nr_records, i;

	while (lo < hi) {
		size_t mid = lo + (hi - lo) / 2;

		if (records[mid].cpu < cpu)
			lo = mid + 1;
		else
			hi = mid;
	}

	/* The insertion sequence preserves the first read of each register. */
	for (i = lo; i < nr_records && records[i].cpu == cpu; i++) {
		if (i == lo || records[i].idx != records[i - 1].idx)
			printf("MSR 0x%x: 0x%llx\n", records[i].idx, records[i].val);
	}
}
