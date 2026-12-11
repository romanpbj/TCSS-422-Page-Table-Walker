/*
 *  memtouch.c - user-space test program for Project 3, Part B
 *
 *  Allocates a buffer with malloc() and touches it in stages, waiting for
 *  ENTER between stages so you can load procReport.ko and look at the
 *  report each time (use a second terminal).
 *
 *  Usage:   ./memtouch <MB>          demand paging experiment (B2)
 *           ./memtouch <MB> fork     copy-on-write experiment (B3)
 *
 *  Build:   gcc -Wall -O2 -o memtouch memtouch.c
 *
 *  University of Washington, Tacoma
 *  TCSS 422 - Operating Systems
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

static void wait_enter(const char *msg)
{
	char line[64];
	printf("%s\n", msg);
	fflush(stdout);
	if (fgets(line, sizeof line, stdin) == NULL) {
		/* stdin closed: just wait a little instead */
		sleep(2);
	}
}

/* write one byte in every page so the kernel must give each page a physical frame */
static void touch(char *buf, size_t size, long pagesz, char value)
{
	for (size_t i = 0; i < size; i += (size_t) pagesz)
		buf[i] = value;
}

int main(int argc, char *argv[])
{
	if (argc < 2 || atoi(argv[1]) <= 0) {
		fprintf(stderr, "Usage: %s <MB> [fork]\n", argv[0]);
		return EXIT_FAILURE;
	}
	long pagesz = sysconf(_SC_PAGESIZE);
	size_t size = (size_t) atoi(argv[1]) * 1024 * 1024;
	int do_fork = (argc > 2 && strcmp(argv[2], "fork") == 0);

	char *buf = malloc(size);
	if (buf == NULL) {
		perror("malloc");
		return EXIT_FAILURE;
	}
	/* first page-aligned address inside the buffer: use it with addr= */
	unsigned long first = ((unsigned long) buf + pagesz - 1) & ~((unsigned long) pagesz - 1);

	printf("memtouch: pid=%d  buffer=%p  first full page=0x%lx  size=%zu MB = %zu pages of %ld bytes\n",
	       getpid(), (void *) buf, first, size >> 20, size / pagesz, pagesz);
	wait_enter("Stage 1: buffer allocated but NOT touched. Run the module now, then press ENTER to touch every page.");

	touch(buf, size, pagesz, 1);
	wait_enter("Stage 2: every page touched. Run the module again, then press ENTER to continue.");

	if (!do_fork) {
		free(buf);
		printf("memtouch: done\n");
		return EXIT_SUCCESS;
	}

	pid_t child = fork();
	if (child < 0) {
		perror("fork");
		return EXIT_FAILURE;
	}
	if (child == 0) {
		printf("memtouch: child pid=%d shares the parent's buffer at the same address 0x%lx\n", getpid(), first);
		wait_enter("Stage 3: after fork, before the child writes. Run the module (walk the same addr in both PIDs), then press ENTER.");
		touch(buf, size, pagesz, 2);                 /* child writes every page: copy-on-write */
		wait_enter("Stage 4: the child wrote every page. Run the module again, then press ENTER to finish.");
		free(buf);
		return EXIT_SUCCESS;
	}
	waitpid(child, NULL, 0);
	free(buf);
	printf("memtouch: done\n");
	return EXIT_SUCCESS;
}
