// kernel_dz.c
// KERNEL FUZZER - Fixed version with all dependencies
// Compile: gcc -o dzfuzzer kernel_dz.c -lpthread -O2 -Wall -lrt
// RUN AS ROOT: sudo ./dzfuzzer

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/random.h>
#include <sys/sendfile.h>
#include <linux/fs.h>
#include <linux/input.h>
#include <errno.h>
#include <time.h>
#include <setjmp.h>
#include <stdarg.h>
#include <dlfcn.h>

// ============ MISSING DEFINITIONS ============
#ifndef FBIOGET_FSCREENINFO
#define FBIOGET_FSCREENINFO 0x4602
#endif

#ifndef DRM_IOCTL_VERSION
#define DRM_IOCTL_VERSION 0x00
#endif

#ifndef SG_IO
#define SG_IO 0x2285
#endif

#ifndef LOOP_GET_STATUS
#define LOOP_GET_STATUS 0x4C01
#endif

#ifndef SOL_MAX
#define SOL_MAX 300
#endif

// ============ FUZZER CONFIGURATION ============
#define MAX_FILE_SIZE       (1024 * 1024 * 10)  // 10MB
#define MAX_IOCTL_ARGS      256
#define MAX_SYSCALL_ARGS    6
#define NUM_THREADS         8   // Reduced for stability
#define FUZZ_ITERATIONS     1000000
#define CRASH_LOG_SIZE      1024

// ============ FUZZER STATE ============
volatile int g_running = 1;
volatile int g_crashes = 0;
volatile int g_hangs = 0;
pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;
FILE *crash_log = NULL;
jmp_buf crash_jmp;

// ============ SYSCALL NUMBERS (x86_64) ============
#define SYS_signal 48  // signal syscall number for x86_64

// ============ FUZZ DATA GENERATION ============
uint64_t get_random_64(void) {
    uint64_t val;
    if (getrandom(&val, sizeof(val), 0) != sizeof(val)) {
        val = rand() | ((uint64_t)rand() << 32);
    }
    return val;
}

uint32_t get_random_32(void) {
    uint32_t val;
    if (getrandom(&val, sizeof(val), 0) != sizeof(val)) {
        val = rand();
    }
    return val;
}

void* get_random_ptr(void) {
    int region = get_random_32() % 6;
    switch(region) {
        case 0: return (void*)0x00000000;  // NULL
        case 1: return (void*)0x41414141;  // Userland pattern
        case 2: return (void*)0xDEADBEEF;  // Deadbeef
        case 3: return (void*)(0xffffffff80000000ULL + (get_random_64() % 0x40000000));
        case 4: return (void*)(get_random_64() & 0x7fffffffffff);
        case 5: return (void*)(0xffffffffffffffffULL - get_random_64());
    }
    return NULL;
}

void generate_random_buffer(uint8_t *buf, size_t size) {
    for (size_t i = 0; i < size; i++) {
        buf[i] = get_random_32() & 0xFF;
    }
}

// ============ CRASH DETECTION ============
void signal_handler(int sig, siginfo_t *info, void *ctx) {
    pthread_mutex_lock(&log_mutex);
    g_crashes++;
    
    time_t now = time(NULL);
    if (crash_log) {
        fprintf(crash_log, "\n[!] CRASH DETECTED at %s", ctime(&now));
        fprintf(crash_log, "[!] Signal: %d (%s)\n", sig, strsignal(sig));
        fprintf(crash_log, "[!] Fault address: %p\n", info->si_addr);
        fprintf(crash_log, "[!] Code: %d\n", info->si_code);
        fflush(crash_log);
    }
    
    printf("\n[!] CRASH #%d: Signal %d at %p\n", g_crashes, sig, info->si_addr);
    
    printf("\n [!] BUG FOUND [%s]",g_crashes);

    

    pthread_mutex_unlock(&log_mutex);
    
    // Longjmp back to fuzzing loop
    longjmp(crash_jmp, 1);
}

void setup_crash_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = signal_handler;
    sa.sa_flags = SA_SIGINFO;
    
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
}

// ============ FILE SYSTEM FUZZING ============
void fuzz_file_operations(const char *path) {
    int fd = open(path, O_RDWR | O_CREAT | O_NOFOLLOW, 0666);
    if (fd < 0) return;
    
    int operation = get_random_32() % 15;
    
    switch(operation) {
        case 0: {
            size_t size = get_random_32() % MAX_FILE_SIZE;
            uint8_t *buf = malloc(size);
            if (buf) {
                read(fd, buf, size);
                free(buf);
            }
            break;
        }
        case 1: {
            size_t size = get_random_32() % MAX_FILE_SIZE;
            uint8_t *buf = malloc(size);
            if (buf) {
                generate_random_buffer(buf, size);
                write(fd, buf, size);
                free(buf);
            }
            break;
        }
        case 2: {
            off_t offset = get_random_64();
            lseek(fd, offset, get_random_32() % 3);
            break;
        }
        case 3: {
            fsync(fd);
            break;
        }
        case 4: {
            fdatasync(fd);
            break;
        }
        case 5: {
            ftruncate(fd, get_random_64());
            break;
        }
        case 6: {
            #ifdef SYS_sendfile
            int out_fd = open("/dev/null", O_WRONLY);
            if (out_fd >= 0) {
                syscall(SYS_sendfile, out_fd, fd, NULL, get_random_32() % 65536);
                close(out_fd);
            }
            #endif
            break;
        }
        case 7: {
            #ifdef SYS_fallocate
            syscall(SYS_fallocate, fd, get_random_32() % 3, get_random_64(), get_random_64());
            #endif
            break;
        }
    }
    
    close(fd);
}

// ============ IOCTL FUZZING ============
struct ioctl_target {
    const char *path;
    unsigned long request;
    const char *name;
};

// Safe ioctl targets (only those that exist on most systems)
struct ioctl_target ioctl_targets[] = {
    {"/dev/mem", 0, "MEM"},
    {"/dev/null", 0, "NULL"},
    {"/dev/zero", 0, "ZERO"},
    {"/dev/random", 0, "RANDOM"},
    {"/dev/urandom", 0, "URANDOM"},
    {"/dev/full", 0, "FULL"},
    {"/proc/self/mem", 0, "PROC_MEM"},
    {"/dev/input/event0", 0x80044501, "INPUT"},
    {"/dev/tty", 0x5401, "TTY"},
    {"/dev/ptmx", 0x5422, "PTMX"},
    {"/dev/console", 0, "CONSOLE"},
};

void fuzz_ioctl(void) {
    int num_targets = sizeof(ioctl_targets) / sizeof(ioctl_targets[0]);
    int idx = get_random_32() % num_targets;
    struct ioctl_target *target = &ioctl_targets[idx];
    
    int flags = O_RDWR;
    if (get_random_32() % 2) flags |= O_NONBLOCK;
    if (get_random_32() % 2) flags |= O_SYNC;
    
    int fd = open(target->path, flags);
    if (fd < 0) return;
    
    // Generate random ioctl
    unsigned long request = target->request;
    if (request == 0) {
        request = _IOC(_IOC_READ|_IOC_WRITE, get_random_32() & 0xFF, 
                      get_random_32() & 0xFF, get_random_32() & 0xFF);
    }
    
    // Generate random arguments
    void *arg = NULL;
    size_t arg_size = 0;
    
    int arg_type = get_random_32() % 5;
    switch(arg_type) {
        case 0:
            arg = NULL;
            break;
        case 1:
            arg_size = get_random_32() % 4096;
            arg = malloc(arg_size);
            if (arg) generate_random_buffer(arg, arg_size);
            break;
        case 2:
            arg_size = get_random_32() % (1024*1024);
            arg = malloc(arg_size);
            if (arg) generate_random_buffer(arg, arg_size);
            break;
        case 3:
            arg = get_random_ptr();
            break;
        case 4: {
            uint64_t stack_var = get_random_64();
            arg = &stack_var;
            break;
        }
    }
    
    long ret = ioctl(fd, request, arg);
    
    if (ret < 0 && errno != EINVAL && errno != ENOTTY && errno != ENOSYS) {
        pthread_mutex_lock(&log_mutex);
        if (crash_log) {
            fprintf(crash_log, "[*] Interesting ioctl: %s, req=0x%lx, ret=%ld, errno=%d\n",
                    target->path, request, ret, errno);
            fflush(crash_log);
        }
        pthread_mutex_unlock(&log_mutex);
    }
    
    if (arg && arg_type != 3 && arg_type != 4) free(arg);
    close(fd);
}

// ============ SYSCALL FUZZING ============
struct syscall_desc {
    long nr;
    const char *name;
    int num_args;
};

struct syscall_desc syscalls[] = {
    {SYS_read, "read", 3},
    {SYS_write, "write", 3},
    {SYS_open, "open", 3},
    {SYS_close, "close", 1},
    {SYS_stat, "stat", 2},
    {SYS_fstat, "fstat", 2},
    {SYS_lseek, "lseek", 3},
    {SYS_mmap, "mmap", 6},
    {SYS_mprotect, "mprotect", 3},
    {SYS_munmap, "munmap", 2},
    {SYS_brk, "brk", 1},
    {SYS_ioctl, "ioctl", 3},
    {SYS_pread64, "pread64", 4},
    {SYS_pwrite64, "pwrite64", 4},
    {SYS_access, "access", 2},
    {SYS_pipe, "pipe", 2},
    {SYS_dup, "dup", 1},
    {SYS_dup2, "dup2", 2},
    {SYS_fcntl, "fcntl", 3},
    {SYS_fsync, "fsync", 1},
    {SYS_fdatasync, "fdatasync", 1},
    {SYS_getcwd, "getcwd", 2},
    {SYS_chdir, "chdir", 1},
    {SYS_mkdir, "mkdir", 2},
    {SYS_rmdir, "rmdir", 1},
    {SYS_creat, "creat", 2},
    {SYS_unlink, "unlink", 1},
    {SYS_chmod, "chmod", 2},
    {SYS_fchmod, "fchmod", 2},
    {SYS_getpid, "getpid", 0},
    {SYS_getppid, "getppid", 0},
    {SYS_getuid, "getuid", 0},
    {SYS_geteuid, "geteuid", 0},
    {SYS_getgid, "getgid", 0},
    {SYS_getegid, "getegid", 0},
    {SYS_getpgid, "getpgid", 1},
    {SYS_getsid, "getsid", 1},
    {SYS_alarm, "alarm", 1},
    {SYS_pause, "pause", 0},
    {SYS_nanosleep, "nanosleep", 2},
    {SYS_socket, "socket", 3},
    {SYS_connect, "connect", 3},
    {SYS_sendto, "sendto", 6},
    {SYS_recvfrom, "recvfrom", 6},
    {SYS_signal, "signal", 2},
    {SYS_kill, "kill", 2},
};

void fuzz_syscall(void) {
    int num_syscalls = sizeof(syscalls) / sizeof(syscalls[0]);
    int idx = get_random_32() % num_syscalls;
    struct syscall_desc *sc = &syscalls[idx];
    
    long args[MAX_SYSCALL_ARGS] = {0};
    
    for (int i = 0; i < sc->num_args; i++) {
        switch(get_random_32() % 10) {
            case 0: args[i] = 0; break;
            case 1: args[i] = get_random_64(); break;
            case 2: args[i] = (long)get_random_ptr(); break;
            case 3: args[i] = get_random_32() & 0xFFF; break;
            case 4: args[i] = get_random_32() % 65536; break;
            case 5: args[i] = get_random_64() % 1024; break;
            case 6: args[i] = get_random_64() % (1024*1024); break;
            case 7: args[i] = -get_random_64(); break;
            case 8: args[i] = 0xFFFFFFFFFFFFFFFF; break;
            case 9: args[i] = 0xDEADBEEFCAFEBABE; break;
        }
    }
    
    long ret = syscall(sc->nr, args[0], args[1], args[2], args[3], args[4], args[5]);
    
    if (ret < 0 && errno != EINVAL && errno != ENOSYS) {
        pthread_mutex_lock(&log_mutex);
        if (crash_log) {
            fprintf(crash_log, "[*] Interesting syscall: %s, ret=%ld, errno=%d\n",
                    sc->name, ret, errno);
            fflush(crash_log);
        }
        pthread_mutex_unlock(&log_mutex);
    }
}

// ============ PROC/SYSFS FUZZING ============
void fuzz_proc_sysfs(void) {
    const char *paths[] = {
        "/proc/self/mem",
        "/proc/self/maps",
        "/proc/self/stat",
        "/proc/self/status",
        "/proc/self/smaps",
        "/proc/self/cmdline",
        "/proc/self/environ",
        "/proc/version",
        "/proc/cpuinfo",
        "/proc/meminfo",
        "/proc/uptime",
        "/proc/loadavg",
        "/proc/interrupts",
        "/proc/iomem",
    };
    
    int idx = get_random_32() % (sizeof(paths)/sizeof(paths[0]));
    
    int fd = open(paths[idx], O_RDONLY);
    if (fd < 0) return;
    
    size_t size = get_random_32() % (1024*1024);
    uint8_t *buf = malloc(size);
    if (buf) {
        read(fd, buf, size);
        free(buf);
    }
    
    close(fd);
}

// ============ NETWORK FUZZING ============
void fuzz_network(void) {
    int domains[] = {AF_INET, AF_INET6, AF_UNIX, AF_NETLINK};
    int domain = domains[get_random_32() % 4];
    int type = get_random_32() % 3;
    int protocol = get_random_32() % 256;
    
    int sock = socket(domain, type, protocol);
    if (sock < 0) return;
    
    int operation = get_random_32() % 10;
    
    switch(operation) {
        case 0: {
            struct sockaddr addr;
            generate_random_buffer((uint8_t*)&addr, sizeof(addr));
            connect(sock, &addr, get_random_32() % sizeof(addr));
            break;
        }
        case 1: {
            size_t size = get_random_32() % 65536;
            uint8_t *buf = malloc(size);
            if (buf) {
                generate_random_buffer(buf, size);
                send(sock, buf, size, get_random_32() % 8);
                free(buf);
            }
            break;
        }
        case 2: {
            size_t size = get_random_32() % 65536;
            uint8_t *buf = malloc(size);
            if (buf) {
                recv(sock, buf, size, get_random_32() % 8);
                free(buf);
            }
            break;
        }
        case 3: {
            int level = get_random_32() % 100;
            int optname = get_random_32() % 256;
            size_t optlen = get_random_32() % 4096;
            uint8_t *optval = malloc(optlen);
            if (optval) {
                generate_random_buffer(optval, optlen);
                setsockopt(sock, level, optname, optval, optlen);
                free(optval);
            }
            break;
        }
    }
    
    close(sock);
}

// ============ MEMORY MAPPING FUZZING ============
void fuzz_memory_mapping(void) {
    int operation = get_random_32() % 8;
    
    switch(operation) {
        case 0: {
            size_t size = get_random_64() % (1024*1024*1024);
            int prot = get_random_32() % (PROT_READ|PROT_WRITE|PROT_EXEC|PROT_NONE);
            int flags = MAP_PRIVATE|MAP_ANONYMOUS;
            if (get_random_32() % 2) flags |= MAP_FIXED;
            if (get_random_32() % 2) flags |= MAP_SHARED;
            
            mmap(get_random_ptr(), size, prot, flags, -1, 0);
            break;
        }
        case 1: {
            size_t size = get_random_64() % (1024*1024);
            int prot = get_random_32() % (PROT_READ|PROT_WRITE|PROT_EXEC|PROT_NONE);
            mprotect(get_random_ptr(), size, prot);
            break;
        }
        case 2: {
            size_t size = get_random_64() % (1024*1024);
            munmap(get_random_ptr(), size);
            break;
        }
        case 3: {
            size_t size = get_random_64() % (1024*1024);
            int advice = get_random_32() % 10;
            madvise(get_random_ptr(), size, advice);
            break;
        }
        case 4: {
            size_t size = get_random_64() % (1024*1024);
            mlock(get_random_ptr(), size);
            break;
        }
    }
}

// ============ FUZZER MAIN LOOP ============
void* fuzzer_thread(void *arg) {
    int thread_id = *(int*)arg;
    
    srand(time(NULL) ^ thread_id ^ getpid());
    
    if (setjmp(crash_jmp) == 0) {
        while (g_running) {
            int technique = get_random_32() % 7;
            
            switch(technique) {
                case 0:
                    fuzz_file_operations("/tmp/fuzz_test");
                    break;
                case 1:
                    fuzz_ioctl();
                    break;
                case 2:
                    fuzz_syscall();
                    break;
                case 3:
                    fuzz_proc_sysfs();
                    break;
                case 4:
                    fuzz_network();
                    break;
                case 5:
                    fuzz_memory_mapping();
                    break;
                case 6:
                    for (int i = 0; i < get_random_32() % 5; i++) {
                        fuzz_ioctl();
                        fuzz_syscall();
                    }
                    break;
            }
            
            if (get_random_32() % 1000 == 0) usleep(100);
        }
    } else {
        pthread_mutex_lock(&log_mutex);
        printf("[*] Thread %d recovered from crash\n", thread_id);
        if (crash_log) {
            fprintf(crash_log, "[*] Thread %d recovered from crash\n", thread_id);
            fflush(crash_log);
        }
        pthread_mutex_unlock(&log_mutex);
    }
    
    return NULL;
}

// ============ MAIN ============
int main(int argc, char **argv) {
    printf("\n");
    printf("╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║              KERNEL FUZZER v2.0 - FUZZ AND REPORT                    ║\n");
    printf("║         Finds: Memory Disclosure, NULL Ptr, UAF, etc              ║\n");
    printf("╚════════════════════════════════════════════════════════════════════╝\n");
    printf("\n");
    
    if (geteuid() != 0) {
        printf("[-] Warning: Running without root privileges\n");
        printf("[*] Some fuzzing paths will be limited\n");
    }
    
    crash_log = fopen("kernel_fuzzer_crashes.log", "a");
    if (!crash_log) {
        printf("[-] Failed to create crash log\n");
        return 1;
    }
    
    setup_crash_handlers();
    
    time_t start = time(NULL);
    fprintf(crash_log, "\n=== FUZZING SESSION STARTED at %s ===\n", ctime(&start));
    fflush(crash_log);
    
    printf("[+] Crash log: kernel_fuzzer_crashes.log\n");
    printf("[+] Starting %d fuzzing threads...\n", NUM_THREADS);
    printf("[+] Press Ctrl+C to stop\n\n");
    
    pthread_t threads[NUM_THREADS];
    int thread_ids[NUM_THREADS];
    
    for (int i = 0; i < NUM_THREADS; i++) {
        thread_ids[i] = i;
        pthread_create(&threads[i], NULL, fuzzer_thread, &thread_ids[i]);
    }
    
    int last_crashes = 0;
    
    while (g_running) {
        sleep(5);
        
        pthread_mutex_lock(&log_mutex);
        if (g_crashes > last_crashes) {
            printf("[!] CRASHES DETECTED: %d (new: %d)\n", g_crashes, g_crashes - last_crashes);
            last_crashes = g_crashes;
        }
        printf("[*] Running: %d seconds, Crashes: %d\n", 
               (int)(time(NULL) - start), g_crashes);
        pthread_mutex_unlock(&log_mutex);
    }
    
    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(threads[i], NULL);
    }
    
    time_t end = time(NULL);
    fprintf(crash_log, "\n=== FUZZING SESSION ENDED at %s ===\n", ctime(&end));
    fprintf(crash_log, "Total crashes: %d, Duration: %ld seconds\n",
            g_crashes, end - start);
    fclose(crash_log);
    
    printf("\n[+] Fuzzing complete!\n");
    printf("[+] Total crashes: %d\n", g_crashes);
    printf("[+] Check kernel_fuzzer_crashes.log for details\n");
    printf("[!] ENJOY HACKING ALG DZLAB");    
    return 0;
}
