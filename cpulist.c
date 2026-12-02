/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Parsing of kernel CPU lists.
 */

#include <stdio.h>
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
unsigned int *parse_cpu_list(const char *s, unsigned int *count)
{
	unsigned int *ids = NULL, *tmp;
	unsigned int n = 0;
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
		if (hi >= MAX_CPUS || n + (hi - lo + 1) > MAX_CPUS)
			goto bad;
		tmp = realloc(ids, (n + (hi - lo + 1)) * sizeof(*ids));
		if (!tmp)
			goto bad;
		ids = tmp;
		for (; lo <= hi; lo++)
			ids[n++] = lo;
		s = end;
		if (*s == ',') {
			s++;
			if (at_end(s))
				goto bad;
		} else if (!at_end(s)) {
			goto bad;
		}
	}
	if (n == 0)
		goto bad;
	*count = n;
	return ids;
bad:
	free(ids);
	return NULL;
}

/* Parse the cpu list held in the file at path, such as a sysfs "online". */
unsigned int *read_cpu_list_file(const char *path, unsigned int *count)
{
	char *line = NULL;
	size_t size = 0;
	unsigned int *ids = NULL;
	FILE *f = fopen(path, "r");

	if (!f)
		return NULL;
	/* A sparse list can be longer than any fixed buffer. */
	if (getline(&line, &size, f) > 0)
		ids = parse_cpu_list(line, count);
	free(line);
	fclose(f);
	return ids;
}
