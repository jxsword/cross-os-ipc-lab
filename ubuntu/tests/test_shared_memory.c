#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>

#define SHM_TEST_SIZE 4096

static int check_bytes(const unsigned char *p, size_t n, unsigned seed)
{
    for (size_t i = 0; i < n; ++i) {
        if (p[i] != (unsigned char)((i + seed) & 0xff)) {
            return -1;
        }
    }
    return 0;
}

static void set_bytes(unsigned char *p, size_t n, unsigned seed)
{
    for (size_t i = 0; i < n; ++i) {
        p[i] = (unsigned char)((i + seed) & 0xff);
    }
}

static int child_verify_fd(int fd, unsigned seed_in, unsigned seed_out)
{
    void *p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        return 10;
    }
    if (check_bytes((const unsigned char *)p, SHM_TEST_SIZE, seed_in) != 0) {
        return 11;
    }
    set_bytes((unsigned char *)p, SHM_TEST_SIZE, seed_out);
    munmap(p, SHM_TEST_SIZE);
    return 0;
}

static int child_verify_posix(const char *name, unsigned seed_in, unsigned seed_out)
{
    int fd = ipc_shm_posix_open(name);
    if (fd < 0) {
        return 15;
    }
    void *p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        close(fd);
        return 16;
    }
    if (check_bytes((const unsigned char *)p, SHM_TEST_SIZE, seed_in) != 0) {
        munmap(p, SHM_TEST_SIZE);
        close(fd);
        return 17;
    }
    set_bytes((unsigned char *)p, SHM_TEST_SIZE, seed_out);
    munmap(p, SHM_TEST_SIZE);
    close(fd);
    return 0;
}

static int child_cow(int fd)
{
    void *p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    if (p == MAP_FAILED) {
        return 20;
    }
    memset(p, 0xCC, SHM_TEST_SIZE);
    munmap(p, SHM_TEST_SIZE);
    return 0;
}

static void test_anon_shared(void)
{
    ipc_test_begin("M03 anon MAP_SHARED|MAP_ANONYMOUS (fork)");
    void *p = NULL;
    p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE,
                   MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        IPC_SKIP("匿名共享映射失败: %s", ipc_last_error_string());
    }
    memset(p, 0, SHM_TEST_SIZE);
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) {
            _exit(128);
        }
        set_bytes((unsigned char *)p, SHM_TEST_SIZE, 17);
        _exit(0);
    }
    IPC_ASSERT(pid > 0);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "anon child status=%d", st);
    IPC_ASSERT(check_bytes((const unsigned char *)p, SHM_TEST_SIZE, 17) == 0);
    munmap(p, SHM_TEST_SIZE);
    (void)ipc_test_end();
    return;
cleanup:
    if (p != NULL && p != MAP_FAILED) {
        munmap(p, SHM_TEST_SIZE);
    }
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        int fd;
        unsigned seed_in, seed_out;
        ipc_lab_parse_int(argv[3], &fd);
        ipc_lab_parse_int(argv[4], (int *)&seed_in);
        if (argc >= 6) {
            ipc_lab_parse_int(argv[5], (int *)&seed_out);
        } else {
            seed_out = seed_in;
        }
        if (strcmp(argv[2], "shm") == 0) {
            int shm_id;
            ipc_lab_parse_int(argv[3], &shm_id);
            void *p = ipc_shm_sysv_attach(shm_id, SHM_TEST_SIZE);
            if (p == MAP_FAILED || p == NULL) {
                return 10;
            }
            if (check_bytes((const unsigned char *)p, SHM_TEST_SIZE, seed_in) != 0) {
                return 11;
            }
            set_bytes((unsigned char *)p, SHM_TEST_SIZE, seed_out);
            return ipc_shm_sysv_detach(p) == 0 ? 0 : 12;
        }
        if (strcmp(argv[2], "verify_posix") == 0) {
            return child_verify_posix(argv[3], seed_in, seed_out);
        }
        if (strcmp(argv[2], "verify") == 0) {
            return child_verify_fd(fd, seed_in, seed_out);
        }
        if (strcmp(argv[2], "cow") == 0) {
            return child_cow(fd);
        }
        return 99;
    }

    ipc_test_begin("M03 SysV / POSIX / memfd / COW shared memory");
    int sysv_id = -1;
    void *sysv_p = NULL;
    int posix_fd = -1;
    void *posix_p = NULL;
    int memfd = -1;
    void *memfd_p = NULL;
    void *cow_p = NULL;
    char posix_name[IPC_LAB_NAME_MAX + 4] = { 0 };
    char base[IPC_LAB_NAME_MAX];

    /* 1. SysV shared memory. */
    ipc_lab_unique_name(base, sizeof(base), "shm");
    sysv_id = shmget(IPC_PRIVATE, SHM_TEST_SIZE, IPC_CREAT | IPC_EXCL | 0600);
    IPC_ASSERT(sysv_id >= 0);
    sysv_p = ipc_shm_sysv_attach(sysv_id, SHM_TEST_SIZE);
    IPC_ASSERT(sysv_p != MAP_FAILED && sysv_p != NULL);
    set_bytes((unsigned char *)sysv_p, SHM_TEST_SIZE, 3);
    char idstr[32];
    snprintf(idstr, sizeof(idstr), "%d", sysv_id);
    const char *args_sysv[] = { idstr, "3", "31", NULL };
    pid_t pid = ipc_harness_spawn("shm", args_sysv, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    IPC_ASSERT(check_bytes((const unsigned char *)sysv_p, SHM_TEST_SIZE, 31) == 0);

    /* 2. POSIX shm_open. */
    snprintf(posix_name, sizeof(posix_name), "/%s", base);
    posix_fd = ipc_shm_posix_create(posix_name, SHM_TEST_SIZE);
    IPC_ASSERT(posix_fd >= 0);
    posix_p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, posix_fd, 0);
    IPC_ASSERT(posix_p != MAP_FAILED);
    set_bytes((unsigned char *)posix_p, SHM_TEST_SIZE, 7);
    const char *args_posix[] = { posix_name, "7", "47", NULL };
    pid = ipc_harness_spawn("verify_posix", args_posix, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    IPC_ASSERT(check_bytes((const unsigned char *)posix_p, SHM_TEST_SIZE, 47) == 0);

    /* 3. memfd + seals. */
    if (ipc_shm_memfd_create("ipc_lab_shm", &memfd) != 0) {
        IPC_SKIP("memfd_create 不可用: %s", ipc_last_error_string());
    }
    IPC_ASSERT(ftruncate(memfd, SHM_TEST_SIZE) == 0);
    memfd_p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0);
    IPC_ASSERT(memfd_p != MAP_FAILED);
    set_bytes((unsigned char *)memfd_p, SHM_TEST_SIZE, 11);
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", memfd);
    const char *args_memfd[] = { fdstr, "11", "51", NULL };
    pid = ipc_harness_spawn("verify", args_memfd, memfd, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    IPC_ASSERT(check_bytes((const unsigned char *)memfd_p, SHM_TEST_SIZE, 51) == 0);

    /* 4. MAP_PRIVATE COW does not propagate back to backing memfd. */
    cow_p = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE, memfd, 0);
    IPC_ASSERT(cow_p != MAP_FAILED);
    const char *args_cow[] = { fdstr, "0", "0", NULL };
    pid = ipc_harness_spawn("cow", args_cow, memfd, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    memset(cow_p, 0xAA, SHM_TEST_SIZE);
    IPC_ASSERT(check_bytes((const unsigned char *)memfd_p, SHM_TEST_SIZE, 51) == 0);
    munmap(cow_p, SHM_TEST_SIZE);
    cow_p = NULL;

    /* 5. Sealing after unmapping writable mappings. */
    IPC_ASSERT(munmap(memfd_p, SHM_TEST_SIZE) == 0);
    memfd_p = NULL;
    IPC_ASSERT(ipc_shm_memfd_seal(memfd, F_SEAL_WRITE | F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) == 0);
    void *ro = mmap(NULL, SHM_TEST_SIZE, PROT_READ, MAP_SHARED, memfd, 0);
    IPC_ASSERT(ro != MAP_FAILED);
    IPC_ASSERT(check_bytes((const unsigned char *)ro, SHM_TEST_SIZE, 51) == 0);
    munmap(ro, SHM_TEST_SIZE);
    void *wr = mmap(NULL, SHM_TEST_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0);
    IPC_ASSERT(wr == MAP_FAILED && (errno == EACCES || errno == EPERM));
    IPC_ASSERT(ftruncate(memfd, SHM_TEST_SIZE / 2) == -1);
    ipc_test_note("F_SEAL_WRITE/GROW/SHRINK/SEAL 生效，ftruncate errno=%s",
                  ipc_last_error_string());
    IPC_ASSERT_ERRNO(fcntl(memfd, F_ADD_SEALS, F_SEAL_SEAL), EPERM);

    test_anon_shared();
    goto cleanup_result;

cleanup:
    (void)ipc_shm_posix_unlink(posix_name);
cleanup_result:
    if (sysv_p != NULL && sysv_p != MAP_FAILED) (void)ipc_shm_sysv_detach(sysv_p);
    if (sysv_id >= 0) (void)ipc_shm_sysv_remove(sysv_id);
    if (posix_p != NULL && posix_p != MAP_FAILED) munmap(posix_p, SHM_TEST_SIZE);
    if (posix_fd >= 0) close(posix_fd);
    if (posix_name[0] != '\0') (void)ipc_shm_posix_unlink(posix_name);
    if (cow_p != NULL && cow_p != MAP_FAILED) munmap(cow_p, SHM_TEST_SIZE);
    if (memfd_p != NULL && memfd_p != MAP_FAILED) munmap(memfd_p, SHM_TEST_SIZE);
    if (memfd >= 0) close(memfd);
    return ipc_test_end();
}
