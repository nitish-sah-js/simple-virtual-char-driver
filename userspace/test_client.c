/* test_client.c - write a message, read it back, and compare. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define DEVICE_PATH "/dev/simple_char"

int main(void)
{
	const char *message = "Character driver round-trip test";
	size_t length = strlen(message);
	char received[128] = { 0 };
	size_t total = 0;
	ssize_t n;
	int fd;

	fd = open(DEVICE_PATH, O_RDWR);
	if (fd < 0) {
		perror("open " DEVICE_PATH);
		return 1;
	}

	n = write(fd, message, length);
	if (n != (ssize_t)length) {
		perror("write");
		goto fail;
	}

	/*
	 * The write moved the file position to the end of the message. Without
	 * this rewind, read() would return 0 (EOF) immediately.
	 */
	if (lseek(fd, 0, SEEK_SET) < 0) {
		perror("lseek");
		goto fail;
	}

	while (total < sizeof(received) - 1) {
		n = read(fd, received + total, sizeof(received) - 1 - total);
		if (n < 0) {
			perror("read");
			goto fail;
		}
		if (n == 0)
			break;
		total += (size_t)n;
	}

	printf("Sent    : %s\n", message);
	printf("Received: %s\n", received);

	if (total != length || memcmp(received, message, length) != 0)
		goto fail;

	close(fd);
	printf("PASS\n");
	return 0;

fail:
	close(fd);
	printf("FAIL\n");
	return 1;
}
