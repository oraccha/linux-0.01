/* ls [-l] [dir] - reads the minix directory file directly (16-byte entries) */
#include "lib.h"

struct dirent { unsigned short ino; char name[14]; };

static void mode_str(unsigned short m, char *s)
{
	const char *rwx = "rwxrwxrwx"; int i;
	s[0] = (m & 0170000) == 0040000 ? 'd' : (m & 0170000) == 0020000 ? 'c' :
	       (m & 0170000) == 0060000 ? 'b' : '-';
	for (i = 0; i < 9; i++) s[i + 1] = (m & (0400 >> i)) ? rwx[i] : '-';
	s[10] = 0;
}

int main(int argc, char **argv)
{
	int lflag = 0, fd, i;
	char *dir = ".";
	struct dirent de;
	static char path[128];
	struct stat st;
	char ms[11];

	for (i = 1; i < argc; i++)
		if (!strcmp(argv[i], "-l")) lflag = 1; else dir = argv[i];
	if ((fd = open(dir, O_RDONLY, 0)) < 0) { puts_fd(2, "ls: cannot open\n"); return 1; }
	while (read(fd, &de, sizeof de) == sizeof de) {
		char name[15];
		if (!de.ino) continue;
		memcpy(name, de.name, 14); name[14] = 0;
		if (lflag) {
			strcpy(path, dir); strcat(path, "/"); strcat(path, name);
			if (stat(path, &st) == 0) {
				mode_str(st.st_mode, ms);
				puts_fd(1, ms);
				putnum(1, st.st_nlink, 10, 3);
				if ((st.st_mode & 0170000) == 0020000 || (st.st_mode & 0170000) == 0060000) {
					putnum(1, st.st_rdev >> 8, 10, 4); puts_fd(1, ",");
					putnum(1, st.st_rdev & 0xff, 10, 3);
				} else
					putnum(1, st.st_size, 10, 8);
				puts_fd(1, " ");
			}
		}
		puts_fd(1, name);
		puts_fd(1, "\n");
	}
	close(fd);
	return 0;
}
