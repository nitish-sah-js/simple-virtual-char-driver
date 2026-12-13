# Test plan

`test_driver.sh` = shell checks, `edge_tests.c` = C checks. Results are in
[test_results.md](test_results.md).

| # | Test | Expected result | Where |
|---|---|---|---|
| 1 | Module loading | `insmod` succeeds, `lsmod` lists it | test_driver.sh |
| 2 | Device registration | Listed in `/proc/devices` | test_driver.sh |
| 3 | Device node creation | `/dev/simple_char` is a character device | test_driver.sh |
| 4 | Open device | Succeeds | edge_tests.c |
| 5 | Write normal text | Full length returned | test_driver.sh (writer) |
| 6 | Read written text | Same bytes | test_driver.sh (reader, test_client, cat) |
| 7 | Empty buffer read | 0 (EOF) | edge_tests.c |
| 8 | Maximum buffer write | 1024 bytes stored and read back | edge_tests.c |
| 9 | Oversized write | 1024 accepted, next write `ENOSPC` | edge_tests.c |
| 10 | Zero-length write | 0, message unchanged | edge_tests.c |
| 11 | Invalid device path | `ENOENT` | edge_tests.c |
| 12 | Multiple opens | Independent positions | edge_tests.c |
| 13 | Partial reads | Continue from the position, then EOF | edge_tests.c |
| 14 | Seek errors | `EINVAL` | edge_tests.c |
| 15 | Shortened message, then write past its end | Gap is zero-filled | edge_tests.c |
| 16 | Invalid user pointer | `EFAULT`, message unchanged | edge_tests.c |
| 17 | Concurrent appends (8 processes) | No record lost or mixed | edge_tests.c |
| 18 | Concurrent readers and writers | No half-written message seen | edge_tests.c |
| 19 | Unload while open | `rmmod` refused | test_driver.sh |
| 20 | Module unloading | Succeeds | test_driver.sh |
| 21 | Resource cleanup | No module, number, node or class left | test_driver.sh |
| 22 | 20 load/unload cycles | All succeed, nothing left | test_driver.sh |
| 23 | Kernel log | No `BUG`, `Oops` or call trace | test_driver.sh |
| 24 | Failed initialisation | Device number released | vm/vm_init.sh (VM only) |

## Not covered

- Failure of `alloc_chrdev_region`, `cdev_add`, `device_create` or `kmalloc`
  (only the `class_create` failure path is forced).
- Kernel memory leak detection with `kmemleak`.
- Signals arriving while waiting for the mutex.
