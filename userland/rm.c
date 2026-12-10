#include "lib.h"
int main(int argc, char **argv)
{
	int i, r = 0;
	for (i = 1; i < argc; i++)
		if (unlink(argv[i]) < 0) { puts_fd(2, "rm: failed: "); puts_fd(2, argv[i]); puts_fd(2, "\n"); r = 1; }
	return r;
}
