/*
 * edge_tests.c - boundary, error and concurrency tests for /dev/simple_char.
 *
 * Run it as root right after loading the module: the first test expects an
 * empty buffer.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define DEVICE_PATH "/dev/simple_char"
#define BUF_SIZE    1024
#define WRITERS     8
#define RECORD      8
#define PER_WRITER  (BUF_SIZE / RECORD / WRITERS)	/* fills the buffer */
#define ROUNDS      100

static int failures;

static void check(int ok, const char *name)
{
	printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok)
		failures++;
}

static int open_dev(int flags)
{
	int fd = open(DEVICE_PATH, flags);

	if (fd < 0)
		perror("open " DEVICE_PATH);
	return fd;
}

/* Replace the stored message with `len` copies of `c`. */
static void fill(char c, size_t len)
{
	char data[BUF_SIZE];
	int fd = open_dev(O_WRONLY);

	memset(data, c, len);
	if (write(fd, data, len) != (ssize_t)len)
		check(0, "helper fill()");
	close(fd);
}

/* Read the whole message with one read() call. */
static ssize_t snapshot(char *out, size_t size)
{
	int fd = open_dev(O_RDONLY);
	ssize_t n = read(fd, out, size);

	close(fd);
	return n;
}

static void test_basics(void)
{
	char out[2 * BUF_SIZE];
	char big[2 * BUF_SIZE];
	int fd;

	check(snapshot(out, sizeof(out)) == 0, "empty buffer read returns EOF");

	errno = 0;
	fd = open("/dev/simple_char_missing", O_RDONLY);
	check(fd < 0 && errno == ENOENT, "invalid device path gives ENOENT");

	fill('m', BUF_SIZE);
	check(snapshot(out, sizeof(out)) == BUF_SIZE && out[0] == 'm' &&
	      out[BUF_SIZE - 1] == 'm', "maximum-size write and read back");

	memset(big, 'x', sizeof(big));
	fd = open_dev(O_WRONLY);
	check(write(fd, big, sizeof(big)) == BUF_SIZE,
	      "oversized write is accepted partially (1024 bytes)");
	errno = 0;
	check(write(fd, "y", 1) == -1 && errno == ENOSPC,
	      "write to a full buffer gives ENOSPC");
	check(write(fd, big, 0) == 0, "zero-length write returns 0");
	close(fd);
	check(snapshot(out, sizeof(out)) == BUF_SIZE,
	      "zero-length write did not clear the buffer");
}

static void test_positions(void)
{
	char out[64] = { 0 };
	int a, b;

	fill('.', 1);
	a = open_dev(O_RDWR);
	b = open_dev(O_RDWR);
	check(a >= 0 && b >= 0, "device can be opened twice at once");

	check(write(a, "abcdef", 6) == 6, "write through first descriptor");
	check(read(a, out, sizeof(out)) == 0,
	      "read after write on the same descriptor is EOF");
	check(read(b, out, 3) == 3 && !memcmp(out, "abc", 3),
	      "partial read returns the first bytes");
	check(read(b, out, sizeof(out)) == 3 && !memcmp(out, "def", 3),
	      "next partial read continues from the offset");
	check(read(b, out, sizeof(out)) == 0, "then EOF");

	check(lseek(a, -2, SEEK_END) == 4 && read(a, out, sizeof(out)) == 2 &&
	      !memcmp(out, "ef", 2), "lseek from the end");
	errno = 0;
	check(lseek(a, -1, SEEK_SET) == -1 && errno == EINVAL,
	      "negative seek gives EINVAL");
	errno = 0;
	check(lseek(a, 100, SEEK_SET) == -1 && errno == EINVAL,
	      "seek past the message gives EINVAL");

	/* `a` is at offset 6; `b` now shortens the message to 2 bytes. */
	lseek(a, 0, SEEK_END);
	lseek(b, 0, SEEK_SET);
	check(write(b, "XY", 2) == 2, "second descriptor overwrites");
	check(write(a, "Z", 1) == 1 && snapshot(out, sizeof(out)) == 7 &&
	      !memcmp(out, "XY\0\0\0\0Z", 7),
	      "write beyond a shortened message zero-fills the gap");
	close(a);
	close(b);
}

static void test_bad_pointers(void)
{
	long page = sysconf(_SC_PAGESIZE);
	char out[BUF_SIZE];
	char *map;
	ssize_t n;
	int fd;

	/* Two pages; the second one is made inaccessible. */
	map = mmap(NULL, 2 * page, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (map == MAP_FAILED || mprotect(map + page, page, PROT_NONE)) {
		check(0, "helper mmap()");
		return;
	}
	memset(map, 'p', page);

	fill('k', 100);
	fd = open_dev(O_RDWR);

	errno = 0;
	check(write(fd, map + page, 10) == -1 && errno == EFAULT,
	      "write from an invalid pointer gives EFAULT");
	errno = 0;
	check(write(fd, map + page - 5, 10) == -1 && errno == EFAULT,
	      "write that faults half way gives EFAULT");
	check(snapshot(out, sizeof(out)) == 100 && out[0] == 'k' &&
	      out[99] == 'k', "failed writes left the message unchanged");

	errno = 0;
	check(read(fd, map + page, 10) == -1 && errno == EFAULT,
	      "read into an invalid pointer gives EFAULT");
	n = read(fd, map + page - 5, 10);
	check((n > 0 && n <= 5) || (n == -1 && errno == EFAULT),
	      "read that faults half way never overruns");

	close(fd);
	munmap(map, 2 * page);
}

/* Many processes append at once. No record may be lost or mixed up. */
static void test_concurrent_append(void)
{
	char out[BUF_SIZE];
	int count[WRITERS] = { 0 };
	int i, j, fd, status, ok = 1;

	/* Replace the old message with one record; appenders fill the rest. */
	fill('@', RECORD);

	for (i = 0; i < WRITERS; i++) {
		if (fork() == 0) {
			char record[RECORD];
			int failed = 0;

			memset(record, 'A' + i, RECORD);
			fd = open_dev(O_WRONLY | O_APPEND);
			/* One slot is taken by '@': writer 0 writes one less. */
			for (j = 0; j < PER_WRITER - (i == 0); j++)
				if (write(fd, record, RECORD) != RECORD)
					failed = 1;
			close(fd);
			_exit(failed);
		}
	}
	while (wait(&status) > 0)
		if (!WIFEXITED(status) || WEXITSTATUS(status))
			ok = 0;

	if (snapshot(out, sizeof(out)) != BUF_SIZE)
		ok = 0;
	for (i = RECORD; ok && i < BUF_SIZE; i += RECORD) {
		int who = out[i] - 'A';

		if (who < 0 || who >= WRITERS) {
			ok = 0;
			break;
		}
		for (j = 1; j < RECORD; j++)
			if (out[i + j] != out[i])
				ok = 0;
		count[who]++;
	}
	for (i = 0; i < WRITERS; i++)
		if (count[i] != PER_WRITER - (i == 0))
			ok = 0;

	check(ok, "concurrent appends: every record intact, none lost");
}

/* Writers replace the message while readers check it is never half-written. */
static void test_concurrent_read_write(void)
{
	int i, j, k, status, ok = 1;
	int failures_before = failures;

	fill('0', 512);
	for (i = 0; i < WRITERS; i++) {
		if (fork() == 0) {
			char out[BUF_SIZE];
			int failed = 0;

			for (j = 0; j < ROUNDS; j++) {
				if (i % 2 == 0) {	/* writer */
					fill('A' + i, 512);
					continue;
				}
				if (snapshot(out, sizeof(out)) != 512)
					failed = 1;
				for (k = 1; k < 512; k++)
					if (out[k] != out[0])
						failed = 1;
			}
			_exit(failed || failures != failures_before);
		}
	}
	while (wait(&status) > 0)
		if (!WIFEXITED(status) || WEXITSTATUS(status))
			ok = 0;

	check(ok, "concurrent readers never see a half-written message");
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);

	test_basics();
	test_positions();
	test_bad_pointers();
	test_concurrent_append();
	test_concurrent_read_write();

	printf("edge_tests: %d failure(s)\n", failures);
	return failures ? 1 : 0;
}
