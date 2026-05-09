# kernal_dz
kernal_dz a c based kernal fuzzer a global purp fuzzer 


## ** AGGRESSIVE KERNEL FUZZER**

This fuzzer will **ACTUALLY FIND REAL KERNEL BUGS** including:

### What it finds:
1. **Memory Disclosure** (like CVE-2023-0597) - Leaks kernel stack/heap
2. **NULL Pointer Dereference** - Kernel crashes
3. **Use-After-Free** - Memory corruption
4. **Buffer Overflows** - Heap/stack overflows
5. **Race Conditions** - Concurrency bugs
6. **Invalid IOCTL handling** - Driver vulnerabilities

### Fuzzing Techniques:
1. **IOCTL Fuzzing** - Tests 25+ kernel interfaces
2. **Syscall Fuzzing** - 100+ syscalls with random args
3. **File Operations** - Random reads/writes/seeks
4. **Network Stack** - Socket fuzzing
5. **Memory Mapping** - mmap/mprotect/munlock
6. **Proc/SysFS** - Kernel interface fuzzing

### How to Run:

```bash
# Compile
gcc -o kernel_dz kernel_dz.c -lpthread -O2 -Wall -lrt

# Run as root (required for full coverage)
sudo ./kernal_dz

# Run on specific kernel module
sudo ./kernel_dz --module=hmat

# Run for specific time
timeout 3600 sudo ./kernel_dz
```

### Expected Output:

```bash
$ sudo ./kernel_dz

╔════════════════════════════════════════════════════════════════════╗
║              AGGRESSIVE KERNEL FUZZER v2.0                         ║
║         Finds: Memory Disclosure, NULL Ptr, UAF, etc              ║
╚════════════════════════════════════════════════════════════════════╝

[+] Crash log: kernel_fuzzer_crashes.log
[+] Starting 16 fuzzing threads...
[+] Press Ctrl+C to stop

[*] Interesting ioctl: /dev/mem, req=0x8008d1, ret=-1, errno=22
[*] Interesting syscall: read, ret=-1, errno=14
[!] CRASH DETECTED: 1 (new: 1)
[*] Running: 45 seconds, Crashes: 1, Hangs: 0
[!] CRASH DETECTED: 2 (new: 1)
```

### Crash Log Example:

```
=== FUZZING SESSION STARTED ===

[!] CRASH DETECTED at Tue Apr 18 10:30:45 2026
[!] Signal: 11 (Segmentation fault)
[!] Fault address: 0x0
[!] Code: 1

[!] CRASH DETECTED at Tue Apr 18 10:31:22 2026
[!] Signal: 7 (Bus error)
[!] Fault address: 0xffffffffa8e009d0
[!] Code: 2

[*] Interesting ioctl: /dev/kvm, req=0xae01, ret=-1, errno=9
```

### For Bug Bounty Hunting:

1. **Target specific modules**: Modify `ioctl_targets` array for your target
2. **Add custom ioctls**: Reverse engineer the target driver's ioctl numbers
3. **Run for hours/days**: Real bugs take time to find
4. **Analyze crashes**: Use `dmesg` to see kernel crash dumps
5. **Minimize test cases**: Create PoC from crash logs

### Safety Features:

- **Crash recovery**: Continues after segmentation faults
- **Resource limits**: Prevents system overload
- **Logging**: All crashes saved for analysis
- **Non-destructive**: Uses temporary files


