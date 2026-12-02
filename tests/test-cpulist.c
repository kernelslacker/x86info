/*
 * Check the kernel CPU list parser.
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <x86info.h>

static int fail;

/* Expect the list to parse to exactly want[0..n-1]; n == 0 means rejected. */
static void check(const char *list, const unsigned int *want, unsigned int n)
{
	unsigned int count = 0, i;
	unsigned int *ids = parse_cpu_list(list, &count);

	if (n == 0) {
		if (ids) {
			fprintf(stderr, "\"%s\" was accepted\n", list);
			fail = 1;
		}
		free(ids);
		return;
	}
	if (!ids || count != n) {
		fprintf(stderr, "\"%s\": got %u ids, want %u\n", list,
			ids ? count : 0, n);
		fail = 1;
		free(ids);
		return;
	}
	for (i = 0; i < n; i++) {
		if (ids[i] != want[i]) {
			fprintf(stderr, "\"%s\": id %u is %u, want %u\n", list,
				i, ids[i], want[i]);
			fail = 1;
			break;
		}
	}
	free(ids);
}

/* Write text to a new temporary file; returns its name, or NULL. */
static char *write_temp(const char *text)
{
	static char path[PATH_MAX];
	const char *tmp = getenv("TMPDIR");
	int fd, len, written;
	FILE *f;

	if (!tmp || !*tmp)
		tmp = "/tmp";
	len = snprintf(path, sizeof(path), "%s/x86info-cpulist-XXXXXX", tmp);
	if (len < 0 || (size_t)len >= sizeof(path))
		return NULL;
	fd = mkstemp(path);
	if (fd < 0)
		return NULL;
	f = fdopen(fd, "w");
	if (!f) {
		close(fd);
		unlink(path);
		return NULL;
	}
	written = fputs(text, f);
	if (fclose(f) == EOF || written == EOF) {
		unlink(path);
		return NULL;
	}
	return path;
}

/* A list longer than any plausible line buffer must be read whole. */
static void check_file(void)
{
	static char text[32768];
	unsigned int count = 0, i, *ids;
	size_t len = 0;
	char *path;

	for (i = 0; i < MAX_CPUS; i += 2)
		len += snprintf(text + len, sizeof(text) - len, "%s%u",
				i ? "," : "", i);
	text[len++] = '\n';
	text[len] = '\0';

	path = write_temp(text);
	ids = path ? read_cpu_list_file(path, &count, NULL) : NULL;
	if (path)
		unlink(path);
	if (!ids || count != MAX_CPUS / 2 || ids[count - 1] != MAX_CPUS - 2) {
		fprintf(stderr, "long list file: got %u ids\n", ids ? count : 0);
		fail = 1;
	}
	free(ids);

	if (read_cpu_list_file("/nonexistent/x86info-online", &count, NULL)) {
		fprintf(stderr, "missing file was accepted\n");
		fail = 1;
	}
}

static int check_truncated_online(void)
{
	char filename[] = "/tmp/x86info-online-XXXXXX";
	unsigned int n = 0, omitted = 0;
	unsigned int *ids;
	int fd = mkstemp(filename);
	int bad;

	if (fd < 0)
		return 1;
	bad = dprintf(fd, "0,%u-%u\n", MAX_CPUS - 1, MAX_CPUS + 1) < 0;
	close(fd);
	ids = read_cpu_list_file(filename, &n, &omitted);
	unlink(filename);
	bad |= !ids || n != 2 || omitted != 2 ||
	       ids[0] != 0 || ids[1] != MAX_CPUS - 1;
	free(ids);
	return bad;
}

int main(void)
{
	static const unsigned int one[] = { 0 };
	static const unsigned int range[] = { 0, 1, 2, 3 };
	static const unsigned int mixed[] = { 0, 1, 2, 3, 8, 10, 11 };
	static const unsigned int top[] = { MAX_CPUS - 1 };

	check("0", one, 1);
	check("0\n", one, 1);
	check("0-3", range, 4);
	check("0-3,8,10-11\n", mixed, 7);
	check("8191", top, 1);

	check("", NULL, 0);
	check("\n", NULL, 0);
	check(",", NULL, 0);
	check("0-3,8,10-11,", NULL, 0);
	check("0,\n", NULL, 0);
	check("0\n1", NULL, 0);
	check("0\n\n", NULL, 0);
	check("a", NULL, 0);
	check("3-1", NULL, 0);
	check("1-", NULL, 0);
	check("1 2", NULL, 0);
	check("0-3x", NULL, 0);
	check("8192", NULL, 0);
	check("0-8192", NULL, 0);
	check("0-8191,0", NULL, 0);

	check_file();

	return check_truncated_online() || fail;
}
