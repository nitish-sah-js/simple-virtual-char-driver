# Implementation notes

All driver code is in `driver/simple_char.c`.

## Structures

- `dev_t dev_number`: major and minor number packed together; `MAJOR()` and
  `MINOR()` unpack it.
- `struct cdev schar_cdev`: the kernel's record of a character device.
- `struct file_operations schar_fops`: a table of function pointers, one per
  system call the driver supports. `.owner = THIS_MODULE` counts open files so
  `rmmod` is refused while the device is in use.
- `struct class *schar_class`: groups the device under `/sys/class`.
- `struct file`: created by the kernel for each `open()`; holds the flags and
  the position.
- `struct inode`: represents the node on disk; not needed here.

## Initialisation and the error path

`schar_init()` performs four steps and uses `goto` labels to undo, in reverse
order, only the steps that succeeded:

| Step | If the next step fails |
|---|---|
| `alloc_chrdev_region` | `unregister_chrdev_region` |
| `cdev_add` | `cdev_del` |
| `class_create` | `class_destroy` |
| `device_create` | (last step) |

`schar_exit()` does the same in the same reverse order.

## `class_create()` across kernel versions

| Kernel | Signature |
|---|---|
| before 6.4 | `class_create(THIS_MODULE, name)` |
| 6.4 and later | `class_create(name)` |

The driver selects the right one with `LINUX_VERSION_CODE`. Both branches were
built and run (5.15 and 6.8). Some distribution kernels backport API changes, so
if this line fails to compile, check `include/linux/device/class.h` in your
headers.

## read and write

`copy_to_user()` and `copy_from_user()` return the number of bytes they could
**not** copy. `read` reports a partial count if only some bytes were copied, and
`-EFAULT` if none were. `write` is all or nothing.

`write` calls `kmalloc()` for a staging copy so that a bad user pointer cannot
damage the stored message.

## Naming

The functions use the prefix `schar_`. An earlier version used `simple_`, which
failed to compile: the kernel already declares `simple_open()` in `linux/fs.h`,
part of its own `simple_*` helper family.

## Logging

`open` and `close` use `pr_info`. Per-call byte counts use `pr_debug`, which is
silent by default, so heavy use does not flood the log. To enable them on a
kernel with dynamic debug:

```bash
echo 'module simple_char +p' | sudo tee /sys/kernel/debug/dynamic_debug/control
```

(Not exercised by the tests.)
