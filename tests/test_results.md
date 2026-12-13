# Actual test results

Run on 13 December 2026 in disposable QEMU virtual machines (4 virtual CPUs)
started from Docker containers, on a Windows 11 host.

| Guest kernel | Headers from | `test_driver.sh` | `edge_tests` | Failed-init check | Raw log |
|---|---|---|---|---|---|
| 6.8.0-155-generic | Ubuntu 24.04 | 17 passed, 0 failed | 0 failures | PASS | [ubuntu-24.04.log](results/ubuntu-24.04.log) |
| 5.15.0-208-generic | Ubuntu 22.04 | 17 passed, 0 failed | 0 failures | PASS | [ubuntu-22.04.log](results/ubuntu-22.04.log) |

Build with `W=1`: no warnings from the source code. The build prints two notes
about the environment (compiler package revision differs, BTF skipped).

## Can the concurrency tests fail?

The tests were also run against a deliberately broken copy of the driver (mutex
removed, and the copy into the buffer slowed with `cond_resched()` to widen the
race), on kernel 6.8:

- "concurrent readers never see a half-written message": **FAIL** (as intended)
- "concurrent appends": still **PASS**, so this test did not detect the missing
  lock.

A passing concurrency test does not prove that no race exists.

## Usage commands on a booted Ubuntu 24.04

A second VM booted Ubuntu 24.04 with systemd, udev and an ordinary user with
`sudo` (kernel 6.8.0-155-generic). The commands in README sections 2.1, 2.2
(shell and Python), 2.4 and 2.5 passed, including loading at boot and access
without `sudo` after a reboot. Raw log:
[ubuntu-24.04-usage.log](results/ubuntu-24.04-usage.log). The "unable to resolve
host" lines come from the test VM's hostname. The harness for this run is not
part of the project.

## Not run

- Physical hardware or a desktop installation.
- WSL2's own kernel.
- QEMU without KVM.
