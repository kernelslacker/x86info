/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Parsing of kernel CPU lists.
 */

#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <x86info.h>

/* The end of the list: the terminator, or a single final newline. */
static int at_end(const char *s)
{
	return !*s || (*s == '\n' && !s[1]);
}

/*
 * Parse a kernel cpu list such as "0-3,8,10-11" into an array of ids.
 * Returns NULL if the list is malformed, has a trailing comma, is empty or
 * names more than MAX_CPUS.
 */
static unsigned int *parse_ids(const char *s, unsigned int *count,
			       unsigned int *omitted)
{
	unsigned int *ids = NULL, *tmp;
	unsigned int n = 0, skipped = 0;
	char *end;

	while (!at_end(s)) {
		unsigned long lo, hi;

		if (*s < '0' || *s > '9')
			goto bad;
		hi = lo = strtoul(s, &end, 10);
		if (*end == '-') {
			s = end + 1;
			if (*s < '0' || *s > '9')
				goto bad;
			hi = strtoul(s, &end, 10);
			if (hi < lo)
				goto bad;
		}
		if (hi > INT_MAX || (hi >= MAX_CPUS && !omitted))
			goto bad;
		if (hi >= MAX_CPUS) {
			unsigned long first = lo >= MAX_CPUS ? lo : MAX_CPUS;
			unsigned long overflow = hi - first + 1;

			if (overflow > UINT_MAX - MAX_CPUS - skipped)
				goto bad;
			skipped += overflow;
			hi = MAX_CPUS - 1;
		}
		if (lo <= hi) {
			if (n + (hi - lo + 1) > MAX_CPUS)
				goto bad;
			tmp = realloc(ids, (n + (hi - lo + 1)) * sizeof(*ids));
			if (!tmp) {
				free(ids);
				return NULL;
			}
			ids = tmp;
			for (; lo <= hi; lo++)
				ids[n++] = lo;
		}
		s = end;
		if (*s == ',') {
			s++;
			if (at_end(s))
				goto bad;
		} else if (!at_end(s)) {
			goto bad;
		}
	}
	if (n == 0) {
		if (!skipped)
			goto bad;
		ids = malloc(sizeof(*ids));
		if (!ids)
			return NULL;
	}
	if (omitted)
		*omitted = skipped;
	*count = n;
	return ids;
bad:
	free(ids);
	errno = EINVAL;
	return NULL;
}

unsigned int *parse_cpu_list(const char *s, unsigned int *count)
{
	return parse_ids(s, count, NULL);
}

/* Parse the cpu list held in the file at path, such as a sysfs "online". */
unsigned int *read_cpu_list_file(const char *path, unsigned int *count,
				 unsigned int *omitted)
{
	char *line = NULL;
	size_t size = 0;
	unsigned int *ids = NULL;
	FILE *f = fopen(path, "r");
	int err;

	if (!f)
		return NULL;
	/* A sparse list can be longer than any fixed buffer. */
	if (getline(&line, &size, f) > 0)
		ids = parse_ids(line, count, omitted);
	else if (feof(f))
		errno = EINVAL;
	err = errno;
	free(line);
	fclose(f);
	errno = err;
	return ids;
}
