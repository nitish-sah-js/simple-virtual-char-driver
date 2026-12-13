/* reader.c - print the message stored in /dev/simple_char. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define DEVICE_PATH "/dev/simple_char"

int main(void)
{
	char chunk[128];	/* deliberately small to show repeated reads */
	size_t total = 0;
	int status = 0;
	int fd;

	fd = open(DEVICE_PATH, O_RDONLY);
	if (fd < 0) {
		perror("open " DEVICE_PATH);
		return 1;
	}

	for (;;) {
		ssize_t n = read(fd, chunk, sizeof(chunk));

		if (n == 0)		/* end of file */
			break;
		if (n < 0) {
			if (errno == EINTR)
				continue;
			perror("read");
			status = 1;
			break;
		}
		if (total == 0)
			printf("Data: ");
		fwrite(chunk, 1, (size_t)n, stdout);
		total += (size_t)n;
	}

	if (total > 0)
		printf("\nRead %zu bytes\n", total);
	else if (status == 0)
		printf("Buffer is empty (EOF)\n");

	if (close(fd) < 0) {
		perror("close");
		status = 1;
	}
	return status;
}
