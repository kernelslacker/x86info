/*
 *  Licensed under the terms of the GNU GPL License version 2.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <x86info.h>

/* Grow an array or terminate with an allocation diagnostic. */
void *xrealloc(void *ptr, size_t count, size_t size)
{
	void *array;

	if (size && count > SIZE_MAX / size) {
		errno = ENOMEM;
		array = NULL;
	} else {
		array = realloc(ptr, count * size);
	}
	if (!array) {
		perror("realloc");
		exit(EXIT_FAILURE);
	}
	return array;
}
