# Simple Virtual Character Device Driver

A Linux kernel module that creates `/dev/simple_char`: a virtual device that
keeps a message of up to 1024 bytes inside the kernel. Any program can store the
message with `write()` and get it back with `read()`. No hardware is needed.

**Contents:** [Quick start](#1-quick-start) ·
[Using it in your system](#2-using-it-in-your-system) ·
[The ideas behind it](#3-the-ideas-behind-it) ·
[How it works](#4-how-it-works) ·
[How we built it and why](#5-how-we-built-it-and-why) ·
[Testing](#6-testing) · [Troubleshooting](#7-troubleshooting) ·
[Limitations](#8-limitations-and-future-improvements)

> A kernel module runs with full privileges. A bug in one can freeze the whole
> machine, so try it in a virtual machine first.

---

## 1. Quick start

### On Ubuntu (a virtual machine is best)

```bash
sudo apt update
sudo apt install build-essential linux-headers-$(uname -r)
make
sudo insmod driver/simple_char.ko
sudo ./userspace/test_client        # prints PASS
sudo rmmod simple_char
```

Keep the project in a path without spaces; the kernel build system cannot handle
them.

### On Windows

WSL2 runs a Microsoft kernel that Ubuntu ships no headers for, so the commands
above do not work there. With Docker Desktop running, this builds and tests the
driver in a throwaway virtual machine (PowerShell, in the project folder):

```powershell
docker build --build-arg UBUNTU=24.04 -t simple-char-vm:24.04 tests/vm
docker run --rm --device /dev/kvm -v "${PWD}:/project:ro" simple-char-vm:24.04
```

That second command runs the tests and shuts the machine down. To **try the
device yourself**, start the machine with a prompt instead:

```powershell
docker run -it --rm --device /dev/kvm -v "${PWD}:/project:ro" simple-char-vm:24.04 bash /opt/vm/run_in_vm.sh shell
```

The driver is already loaded and you are root:

```bash
writer "hello"
reader
test_client
cat /dev/simple_char
rmmod simple_char
exit
```

Everything is discarded on `exit`. For a permanent setup, install Ubuntu in
VirtualBox, VMware or Hyper-V and follow the Ubuntu steps.

---

## 2. Using it in your system

All commands are for Ubuntu, run from the project folder.

### 2.1 Step by step

| # | Command | What it does and why |
|---|---|---|
| 1 | `uname -r` | Shows the kernel version. The module must be built for exactly this one |
| 2 | `sudo apt install build-essential linux-headers-$(uname -r)` | Installs the compiler, Make and the matching kernel headers |
| 3 | `make` | Builds `driver/simple_char.ko` and the programs |
| 4 | `sudo insmod driver/simple_char.ko` | Loads the module into the running kernel |
| 5 | `lsmod \| grep simple_char` | Confirms the module is loaded |
| 6 | `ls -l /dev/simple_char` | Confirms the device file exists |
| 7 | `sudo ./userspace/writer "Hello kernel"` | Stores a message |
| 8 | `sudo ./userspace/reader` | Prints the message |
| 9 | `sudo ./userspace/test_client` | Writes, reads back and compares |
| 10 | `sudo dmesg \| grep simple_char` | Shows what the driver logged |
| 11 | `sudo rmmod simple_char` | Unloads the module. The message is lost |
| 12 | `lsmod \| grep simple_char; ls /dev/simple_char` | Confirms both are gone |

`sudo` is needed because the device file starts out as root only. Section 2.4
removes that need.

Expected output (the major number, 241 here, can differ):

```
$ ls -l /dev/simple_char
crw------- 1 root root 241, 0 ... /dev/simple_char

$ sudo ./userspace/writer "Hello kernel"
Wrote 12 of 12 bytes

$ sudo ./userspace/reader
Data: Hello kernel
Read 12 bytes

$ sudo ./userspace/test_client
Sent    : Character driver round-trip test
Received: Character driver round-trip test
PASS
```

At step 12, `lsmod` prints nothing and `ls` says `No such file or directory`.

### 2.2 From your own programs

The device behaves like a small file, so anything that can open a file can use
it.

**Shell** (after section 2.4, or inside a root shell from `sudo -i`):

```bash
echo "hi from the shell" > /dev/simple_char    # replace the message
cat /dev/simple_char                           # read it
printf "appended\n" >> /dev/simple_char        # add to the end
```

Without that, `sudo echo hi > /dev/simple_char` fails, because your own shell
(not `sudo`) performs the `>`. Use `echo hi | sudo tee /dev/simple_char`.

**C:**

```c
int fd = open("/dev/simple_char", O_RDWR);
write(fd, "hello", 5);
lseek(fd, 0, SEEK_SET);               /* rewind, or read() returns 0 */
ssize_t n = read(fd, buf, sizeof(buf));
close(fd);
```

Full versions with error handling are in [userspace/](userspace/).

**Python:**

```python
import os

fd = os.open("/dev/simple_char", os.O_RDWR)
os.write(fd, b"hello from python")
os.lseek(fd, 0, os.SEEK_SET)        # rewind before reading
print(os.read(fd, 1024).decode())
os.close(fd)
```

### 2.3 Rules to remember

| Action | Result |
|---|---|
| Write after opening | Replaces the whole message |
| Write again on the same open file | Continues after the previous write |
| Append (`>>`, `O_APPEND`) | Adds to the end |
| Write more than 1024 bytes | The first 1024 are stored; the rest fails with `No space left on device` |
| Read right after writing, same open file | Returns nothing; rewind or reopen |
| Close the program | The message stays |
| Unload the module or reboot | The message is lost |

### 2.4 Install it permanently (optional)

`insmod` lasts only until reboot. These commands load the driver at every boot:

```bash
make module
sudo make -C /lib/modules/$(uname -r)/build M=$PWD/driver modules_install
sudo depmod -a
sudo modprobe simple_char
echo simple_char | sudo tee /etc/modules-load.d/simple_char.conf
```

| Command | Why |
|---|---|
| `modules_install` | Copies the module into the kernel's module folder. A "missing System.map, skipping depmod" warning is why the next line exists |
| `depmod -a` | Updates the index that `modprobe` searches |
| `modprobe` | Loads by name, no file path needed |
| `/etc/modules-load.d/...` | List of modules loaded at boot |

To use the device **without `sudo`**, give a group access:

```bash
sudo groupadd -f simplechar
sudo usermod -aG simplechar $USER
echo 'KERNEL=="simple_char", GROUP="simplechar", MODE="0660"' | sudo tee /etc/udev/rules.d/99-simple-char.rules
sudo reboot
```

The udev rule sets the owner and permissions each time the device appears. The
reboot also applies your new group. Only members of `simplechar` get access;
avoid mode `0666`, which would let every user read and change the message.

After a **kernel update**, run the install commands again: a module only works
on the kernel it was built for.

### 2.5 Uninstall

```bash
sudo modprobe -r simple_char
sudo rm "$(modinfo -n simple_char)"
sudo rm /etc/modules-load.d/simple_char.conf /etc/udev/rules.d/99-simple-char.rules
sudo depmod -a
sudo groupdel simplechar
```

---

## 3. The ideas behind it

**Character device.** Linux shows devices as files under `/dev`. A character
device is read and written as a stream of bytes (serial ports, `/dev/null`); a
block device (a disk) moves fixed-size blocks. The kernel finds the right driver
through the file's **device number**: the *major* number picks the driver, the
*minor* number picks one device of it.

**Kernel module.** Code that can be added to a running kernel and removed again
without rebooting or rebuilding the kernel. That is why a driver is written as
one.

**User space and kernel space.** Ordinary programs run in user space and can
touch only their own memory. The kernel can touch everything, so a mistake there
affects the whole system. Programs cross over only through **system calls**, and
the kernel never trusts a pointer passed that way: it copies with
`copy_from_user()` and `copy_to_user()`, which fail safely on a bad pointer.

---

## 4. How it works

```
 User space     writer / reader / test_client / cat / echo / Python
                     |  open() read() write() lseek() close()
 ====================|============================================
 Kernel space   /dev/simple_char
                     |
                character device layer (finds the driver by major/minor)
                     |
                schar_open / read / write / llseek / release
                     |
                mutex  -->  kernel_buffer[1024] + buffer_len
```

**Loading** (`schar_init`): reserve a device number, register the file
operations, create a class, create the device. If a step fails, the earlier ones
are undone in reverse order.

**Writing:** `open` creates a file object at position 0. `write` copies your
bytes into temporary kernel memory, locks the mutex, copies them into the
buffer, updates the length and position, and unlocks.

**Reading:** `read` locks the mutex, copies the bytes from the current position
to your program, and moves the position. At the end it returns 0, which means
end of file.

**Unloading** (`schar_exit`): undo the loading steps in reverse order.

### Important kernel functions

| Function | Purpose |
|---|---|
| `alloc_chrdev_region()` / `unregister_chrdev_region()` | Reserve and release the device number |
| `cdev_init()` | Attach the table of file operations |
| `cdev_add()` / `cdev_del()` | Make the device live, or remove it |
| `class_create()` / `class_destroy()` | Create or remove `/sys/class/simple_char` |
| `device_create()` / `device_destroy()` | Make `/dev/simple_char` appear or disappear |
| `copy_from_user()` / `copy_to_user()` | Safe copies; they return the number of bytes **not** copied |
| `kmalloc()` / `kfree()` | Allocate and free kernel memory |
| `mutex_lock_interruptible()` / `mutex_unlock()` | Let one task at a time use the buffer |
| `fixed_size_llseek()` | Standard seek logic for data of known size |
| `pr_info()` / `pr_err()` | Write to the kernel log (`printk` with a level) |
| `module_init()` / `module_exit()` | Name the load and unload functions |

More detail: [docs/architecture.md](docs/architecture.md) and
[docs/implementation.md](docs/implementation.md).

---

## 5. How we built it and why

### 5.1 Check the environment first

The development machine runs Windows 11 with Ubuntu 24.04 under WSL2. Checking
it showed three obstacles:

- The WSL kernel (6.6.87.2-microsoft) had no headers installed, and Ubuntu does
  not package them.
- GCC and Make were not installed in WSL.
- A crashing module would take down WSL itself.

So the driver is built and tested in **QEMU virtual machines started from Docker
containers**. Each run gets a real Ubuntu kernel with matching headers, and a
crash only kills a disposable machine.

### 5.2 Design decisions

| Decision | Why |
|---|---|
| One fixed 1024-byte buffer | Easy to follow, and every bounds check is visible |
| A position per open file | How Linux files already behave, so `cat`, `echo` and C code work as expected |
| A write ends the message where it ends | A new write replaces old text without leaving a tail behind |
| Support `lseek` | Lets one program write, rewind and read on one descriptor |
| Support `O_APPEND` | So that `>>` does what users expect |
| Mutex, not spinlock | Copying to user memory can sleep, which is forbidden under a spinlock |
| Copy into temporary memory before locking | A bad pointer cannot leave a half-changed message |
| Device file is root only | Safe default; section 2.4 grants a group instead |
| Check the kernel version for `class_create()` | Its arguments changed in Linux 6.4 |
| Per-read and per-write messages use `pr_debug` | Heavy use would flood the kernel log |

### 5.3 Order of work

1. Inspected the machine.
2. Fixed the design above.
3. Wrote the driver.
4. Wrote `writer`, `reader` and `test_client`.
5. Wrote the automated tests and the test VM.
6. Built, fixed errors and ran the tests on two kernel versions.
7. Checked that a test can actually fail.
8. Booted a full Ubuntu and ran the usage commands in section 2.

### 5.4 What went wrong, and what we learned

- **The first build failed.** The functions were named `simple_open` and so on,
  and the kernel already declares `simple_open()`. They now start with `schar_`.
- **A log check could have passed on an empty log.** Thousands of messages from
  the stress tests can push older ones out of the kernel log. We reduced the
  logging, enlarged the log in the VM and made the test confirm that its start
  marker is still there.
- **A passing concurrency test proves little.** We removed the mutex on purpose.
  The read/write test then failed, as it should; the append test still passed,
  so it does not prove that the locking works.

---

## 6. Testing

```bash
make
sudo bash tests/test_driver.sh     # the module must not be loaded or installed
```

The script loads the module, tests normal use, limits, bad pointers, concurrent
access and cleanup, then unloads it. Plan:
[tests/test_cases.md](tests/test_cases.md). Actual results:
[tests/test_results.md](tests/test_results.md).

`test_client` and `writer` replace the stored message, and `edge_tests` expects a
freshly loaded module.

---

## 7. Troubleshooting

| Symptom | Fix |
|---|---|
| `.../build: No such file or directory` | Install `linux-headers-$(uname -r)`; on WSL2 use a VM |
| `insmod: Invalid module format` | `make clean && make` on this machine |
| `insmod: Key was rejected by service` | Secure Boot blocks unsigned modules: use a VM with it off |
| `insmod: File exists` | Already loaded |
| `rmmod: Module simple_char is in use` | Close the program that has the device open |
| `Permission denied` | Use `sudo`, or set up section 2.4 |
| Read returns nothing | Rewind with `lseek` or open the device again |

"Taints kernel" and "module verification failed" in the log are expected for an
unsigned module. More: [docs/troubleshooting.md](docs/troubleshooting.md).

---

## 8. Limitations and future improvements

- One 1024-byte buffer shared by everyone who opens the device.
- Data does not survive unloading or reboot.
- The buffer cannot be emptied without reloading (`O_TRUNC` is ignored).
- `read()` returns end of file instead of waiting for new data.
- A write with a partly invalid pointer stores nothing.
- The module is unsigned, and is not rebuilt automatically after kernel updates.
- Tested on x86_64 virtual machines only; not on physical hardware, ARM or WSL2.

Possible next steps: several devices with their own buffers, a configurable
size, `ioctl` to clear the buffer, blocking reads, and DKMS to rebuild after
kernel updates.

---

## Project layout and tools

```
simple-virtual-char-driver/
├── Makefile       builds the module and the programs
├── driver/        kernel code: simple_char.c and its Makefile
├── userspace/     writer.c, reader.c, test_client.c
├── tests/         test_driver.sh, edge_tests.c, plan, results, vm/
└── docs/          architecture, implementation, troubleshooting
```

Added beyond the original plan: the top-level `Makefile` (one command builds
everything), `edge_tests.c` (bad pointers need C), `tests/vm/` (safe testing),
the result files (actual output kept apart from expected) and `.gitattributes`
(Unix line endings on Windows).

Tools: C, GNU Make, GCC, Ubuntu kernel headers, Bash; Docker and QEMU for the
test VM.
