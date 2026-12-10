/* sh - a minimal shell for Linux 0.01 (stand-in for the missing bash.Z).
 * Builtins: cd, exit, sync, help.  Anything else is looked up in /bin. */
#include "lib.h"

static char *envp[] = { "HOME=/usr/root", "PATH=/bin", NULL };

static int split(char *s, char **av, int max)
{
	int n = 0;
	while (*s && n < max - 1) {
		while (*s == ' ' || *s == '\t') *s++ = 0;
		if (!*s) break;
		av[n++] = s;
		while (*s && *s != ' ' && *s != '\t') s++;
	}
	av[n] = NULL;
	return n;
}

/*
 * 0.01's tty_read() does not stop at a newline in canonical mode: it hands
 * back everything typed so far, possibly several lines. Buffer and split.
 */
static int getline(char *line, int max)
{
	static char buf[512];
	static int len;
	int i, n;

	for (;;) {
		for (i = 0; i < len; i++)
			if (buf[i] == '\n') {
				if (i >= max) i = max - 1;
				memcpy(line, buf, i); line[i] = 0;
				memcpy(buf, buf + i + 1, len - i - 1);
				len -= i + 1;
				return 1;
			}
		if (len == sizeof buf) len = 0;		/* overlong line: drop */
		n = read(0, buf + len, sizeof buf - len);
		if (n <= 0) return 0;
		len += n;
	}
}

int main(int argc, char **argv)
{
	static char line[256], path[64];
	char *av[16];
	int pid, status;

	puts_fd(1, "\nLinux 0.01 mini shell. Type 'help'.\n");
	for (;;) {
		puts_fd(1, "# ");
		if (!getline(line, sizeof line)) exit(0);
		if (!split(line, av, 16)) continue;
		if (!strcmp(av[0], "exit")) exit(0);
		if (!strcmp(av[0], "help")) {
			puts_fd(1, "builtins: cd exit sync help\n"
				   "commands: ls cat echo mkdir rm\n");
			continue;
		}
		if (!strcmp(av[0], "sync")) { sync(); continue; }
		if (!strcmp(av[0], "cd")) {
			if (chdir(av[1] ? av[1] : "/usr/root") < 0)
				puts_fd(2, "cd: no such directory\n");
			continue;
		}
		if (av[0][0] == '/' || av[0][0] == '.') path[0] = 0;
		else strcpy(path, "/bin/");
		strcat(path, av[0]);
		if ((pid = fork()) == 0) {
			execve(path, av, envp);
			puts_fd(2, av[0]); puts_fd(2, ": command not found\n");
			exit(127);
		}
		if (pid < 0) { puts_fd(2, "fork failed\n"); continue; }
		while (waitpid(-1, &status, 0) != pid)
			;
	}
}
