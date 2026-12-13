# Troubleshooting

Look at the kernel log first: `sudo dmesg | tail -n 30`.

| Symptom | Cause | Fix |
|---|---|---|
| `/lib/modules/.../build: No such file or directory` | Headers missing | `sudo apt install linux-headers-$(uname -r)`. If the package does not exist (WSL2, custom kernels), use an Ubuntu VM |
| `make: command not found` / `gcc: command not found` | Build tools missing | `sudo apt install build-essential` |
| Build fails with a path cut off at a space | kbuild cannot handle spaces | Move the project |
| `class_create` argument error | API differs from the version check | Check `include/linux/device/class.h` in your headers |
| `insmod: Invalid module format` | Built for another kernel | `make clean && make` on the target machine |
| `insmod: Key was rejected by service` | Secure Boot requires signed modules | Use a VM with Secure Boot off, or sign the module with your own enrolled key (MOK). Do not weaken a real machine |
| `insmod: File exists` | Already loaded | `sudo rmmod simple_char` |
| `rmmod: Module simple_char is in use` | A process has the device open | `sudo lsof /dev/simple_char`, then close that program |
| `open: No such file or directory` | Module not loaded | `lsmod \| grep simple_char`, then `insmod` |
| `open: Permission denied` | Node is root only | Run with `sudo`, or add the udev rule in README section 2.4 |
| `write: No space left on device` | Position is at 1024 | Open the device again to replace the message |
| `read` returns nothing after `write` | Position is at the end | `lseek(fd, 0, SEEK_SET)` or reopen |
| "taints kernel", "module verification failed" | Unsigned out-of-tree module | Expected |
| Warning that the compiler differs | Ubuntu compiler update newer than the kernel build | Harmless when only the package revision differs |
| "Skipping BTF generation" | No `vmlinux` installed | Harmless |
| Test script says "missing ... run 'make' first" | Not built | `make` |

If the kernel prints `BUG:` or `Oops`, do not keep using that system: reboot the
VM and inspect the log.
