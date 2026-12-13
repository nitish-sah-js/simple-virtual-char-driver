# Architecture

## How user space reaches the driver

1. `insmod` runs `schar_init()`. It reserves a device number, registers a `cdev`
   holding the `file_operations` table, and calls `device_create()`.
2. `device_create()` makes devtmpfs (managed further by udev) create
   `/dev/simple_char` with that major and minor number.
3. A program opens the path. The kernel sees a character device node, looks up
   the `cdev` for its number and uses our `file_operations` for that open file.
4. Later system calls on the descriptor are dispatched to our functions.

## Buffer management

| State | Meaning |
|---|---|
| `kernel_buffer[1024]` | The stored bytes (binary safe, no terminating zero) |
| `buffer_len` | How many bytes of the buffer are valid |
| `file->f_pos` (`*ppos`) | Read/write position, one per open file |
| `buffer_lock` | Mutex guarding `kernel_buffer` and `buffer_len` |

Rule that always holds: `buffer_len <= 1024`.

## Behaviour of each operation

| Call | Behaviour | Returns |
|---|---|---|
| `open` | Logs; new position is 0 | 0 |
| `read` | Copies from the position, at most to `buffer_len` | bytes read, 0 at end, `-EFAULT` |
| `write` | Stores at the position (at the end with `O_APPEND`); the message ends where the write ends | bytes stored, `-ENOSPC`, `-EFAULT`, `-ENOMEM` |
| `lseek` | Moves within `0..buffer_len` | new position, `-EINVAL` |
| `close` | Logs when the last reference to the open file is dropped | 0 |

`-ERESTARTSYS` is returned if a signal arrives while waiting for the mutex; the
kernel restarts the call or reports `EINTR`.

## Why read after write returns nothing on the same descriptor

The position is shared by reads and writes. After writing 5 bytes it is 5, which
is the end of the message, so `read()` reports EOF. Either `lseek(fd, 0,
SEEK_SET)` first (as `test_client` does) or open the device again (as `writer`
followed by `reader` does).

## One complete round trip

Writing `"Hello"`:

1. `open("/dev/simple_char", O_WRONLY)` → system call → the kernel creates a
   `struct file` with position 0 → `schar_open()` logs → a file descriptor is
   returned.
2. `write(fd, "Hello", 5)` → the VFS checks the descriptor and the address range
   → `schar_write()`.
3. The count is limited to 1024. A temporary kernel buffer is allocated and
   `copy_from_user()` fills it.
4. The mutex is taken. The position (0) is checked against the size. The bytes
   are copied into `kernel_buffer`, `buffer_len = 5`, position = 5.
5. The mutex is released, the temporary buffer freed, and 5 is returned.
6. `close(fd)` → `schar_release()` logs.

Reading it back:

1. `open(..., O_RDONLY)` creates a **new** `struct file` with position 0.
2. `read(fd, buf, 128)` → `schar_read()` takes the mutex, limits the count to
   the 5 available bytes, `copy_to_user()` copies them, position = 5.
3. 5 is returned.
4. The next `read()` finds position == `buffer_len` and returns 0: end of file.
5. `close(fd)`.

## Concurrency

The mutex makes each `read()` and each `write()` atomic with respect to the
buffer. Copying from user space happens *before* taking the lock, so a slow or
faulting user page cannot leave a half-updated message.

Atomicity is per call. A reader using several small `read()` calls can see a
writer change the message between two of them.
