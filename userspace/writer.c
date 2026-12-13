/* writer.c - store a text message in /dev/simple_char. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define DEVICE_PATH "/dev/simple_char"

int main(int argc, char *argv[])
{
	const char *text = argc > 1 ? argv[1] : "Hello from user space!";
	size_t length = strlen(text);
	size_t done = 0;
	int status = 0;
	int fd;

	fd = open(DEVICE_PATH, O_WRONLY);
	if (fd < 0) {
		perror("open " DEVICE_PATH);
		return 1;
	}

	/* write() may store fewer bytes than asked, so loop until done. */
	while (done < length) {
		ssize_t n = write(fd, text + done, length - done);

		if (n < 0) {
			if (errno == EINTR)
				continue;
			perror("write");	/* ENOSPC: the buffer is full */
			status = 1;
			break;
		}
		done += (size_t)n;
	}

	printf("Wrote %zu of %zu bytes\n", done, length);

	if (close(fd) < 0) {
		perror("close");
		status = 1;
	}
	return status;
}
