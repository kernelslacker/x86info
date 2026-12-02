/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Linux specific routines for caching /dev/cpu/N/ descriptors.
 */

#if defined(__linux__) && !defined(CPUID_REPLAY)

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
#include <sys/resource.h>
#include <x86info.h>

const char *cpudev_dir = "/dev/cpu";

#define CPUDEV_PATH_MAX	256

/* True if sysfs says the CPU exists but is offline, as after a hot-unplug. */
static bool cpu_is_offline(unsigned int cpu)
{
	char path[CPUDEV_PATH_MAX];
	FILE *f;
	int c = EOF;

	(void)snprintf(path, sizeof(path),
		       "/sys/devices/system/cpu/cpu%u/online", cpu);
	f = fopen(path, "r");
	if (f) {
		c = fgetc(f);
		fclose(f);
	}
	return c == '0';
}

static pthread_mutex_t fd_lock = PTHREAD_MUTEX_INITIALIZER;

/* Called with fd_lock held. */
static int cpudev_fd(int *fds, unsigned int cpu, const char *node)
{
	static unsigned int reported;
	unsigned int bit = strcmp(node, "msr") == 0 ? 2 : 1;
	char path[CPUDEV_PATH_MAX];
	struct rlimit limit;
	int fh, err;

	if (fds[cpu] > CPUDEV_CLOSED)
		return fds[cpu] - 1;
	if (fds[cpu] == CPUDEV_FAILED) {
		errno = ENODEV;
		return -1;
	}

	(void)snprintf(path, sizeof(path), "%s/%u/%s", cpudev_dir, cpu, node);
	fh = open(path, O_RDONLY | O_CLOEXEC);
	if (fh != -1) {
		if (getrlimit(RLIMIT_NOFILE, &limit) == 0 &&
		    (rlim_t)fh + 1 < limit.rlim_cur)
			fds[cpu] = fh + 1;
		return fh;
	}

	err = errno;
	if (err == EMFILE || err == ENFILE)
		return -1;

	fds[cpu] = CPUDEV_FAILED;
	if (err == ENOENT) {
		if (!cpu_is_offline(cpu) &&
		    !(reported & bit)) {
			reported |= bit;
			fprintf(stderr, "%s: %s. Try 'modprobe %s'.\n", path,
				strerror(err), node);
		}
	} else if (err != EACCES && err != EPERM) {
		errno = err;
		perror(path);
	}
	errno = ENODEV;
	return -1;
}

ssize_t cpudev_pread(int *fds, unsigned int cpu, const char *node,
		     void *buf, size_t len, off_t off)
{
	ssize_t ret;
	int fh, err;

	if (cpu >= MAX_CPUS) {
		errno = ENODEV;
		return -1;
	}

	pthread_mutex_lock(&fd_lock);
	fh = cpudev_fd(fds, cpu, node);
	if (fh < 0 || fds[cpu] > CPUDEV_CLOSED) {
		pthread_mutex_unlock(&fd_lock);
		return fh < 0 ? -1 : pread(fh, buf, len, off);
	}

	/* Keep the final descriptor slot available for the next device read. */
	ret = pread(fh, buf, len, off);
	err = errno;
	close(fh);
	pthread_mutex_unlock(&fd_lock);
	errno = err;
	return ret;
}

#endif	/* __linux__ */
