#include "lib.h"
int main(int argc, char **argv)
{
	static char buf[1024];
	int i, fd, n;
	for (i = 1; i < argc || i == 1; i++) {
		fd = argc > 1 ? open(argv[i], O_RDONLY, 0) : 0;
		if (fd < 0) { puts_fd(2, "cat: cannot open "); puts_fd(2, argv[i]); puts_fd(2, "\n"); continue; }
		while ((n = read(fd, buf, sizeof buf)) > 0) write(1, buf, n);
		if (fd) close(fd);
		if (argc == 1) break;
	}
	return 0;
}
