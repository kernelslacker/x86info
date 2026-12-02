/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Cache size formatting shared by the vendors.
 */

#include <stdio.h>
#include <x86info.h>

/* "32KB", or "2MB" when the size is a whole number of megabytes. */
const char *format_cache_size(unsigned long long kb, char *buf, size_t len)
{
	if (kb >= 1024 && kb % 1024 == 0)
		snprintf(buf, len, "%lluMB", kb / 1024);
	else
		snprintf(buf, len, "%lluKB", kb);
	return buf;
}
