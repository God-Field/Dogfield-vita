#include <atomic>
#include <cstdint>
#include <new>
#include <openssl/crypto.h>
#include <psp2/kernel/threadmgr.h>
#include <pthread.h>

/**
 * Replaces the whole file threads_pthread.c of OpenSSL: with every function of it defined here, the linker leaves that one out.
 *
 * OpenSSL has a lock in each certificate, key and connection, and builds them from the read-write locks of the Vita's pthread
 * library, which take several semaphores each. A real console refuses more than about 2000 of those in an app, so that loading the
 * 113 certificate authorities used them up, and OpenSSL failed at whatever came next: "error adding trust anchors", "insufficient
 * randomness", "could not create a context". Emulators have no such limit. These locks are only a number in memory.
 */

namespace {

/** How many read, or -1 while one writes. Readers never wait for a waiting writer, so a thread may read twice. */
using Lock = std::atomic<int32_t>;

Lock& of(CRYPTO_RWLOCK* lock) {
    return *static_cast<Lock*>(lock);
}

/** Lets the other thread go on, which may have a lower priority: the locks are held for microseconds. */
void waitABit(int& tries) {
    if (++tries > 20) sceKernelDelayThread(tries > 200 ? 1000 : 50);
}

} // namespace

extern "C" {

CRYPTO_RWLOCK* CRYPTO_THREAD_lock_new(void) {
    void* memory = OPENSSL_zalloc(sizeof(Lock));
    return memory ? new (memory) Lock(0) : nullptr;
}

int CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK* lock) {
    for (int tries = 0;; waitABit(tries)) {
        int32_t readers = of(lock).load(std::memory_order_relaxed);
        if (readers >= 0 && of(lock).compare_exchange_weak(readers, readers + 1, std::memory_order_acquire)) return 1;
    }
}

int CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK* lock) {
    for (int tries = 0;; waitABit(tries)) {
        int32_t nobody = 0;
        if (of(lock).compare_exchange_weak(nobody, -1, std::memory_order_acquire)) return 1;
    }
}

int CRYPTO_THREAD_unlock(CRYPTO_RWLOCK* lock) {
    if (of(lock).load(std::memory_order_relaxed) < 0) of(lock).store(0, std::memory_order_release);
    else of(lock).fetch_sub(1, std::memory_order_release);
    return 1;
}

void CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK* lock) {
    OPENSSL_free(lock);
}

int CRYPTO_atomic_add(int* value, int amount, int* result, CRYPTO_RWLOCK*) {
    *result = __atomic_add_fetch(value, amount, __ATOMIC_ACQ_REL);
    return 1;
}

int CRYPTO_THREAD_run_once(CRYPTO_ONCE* once, void (*init)(void)) {
    return pthread_once(once, init) == 0;
}
int CRYPTO_THREAD_init_local(CRYPTO_THREAD_LOCAL* key, void (*cleanup)(void*)) {
    return pthread_key_create(key, cleanup) == 0;
}
void* CRYPTO_THREAD_get_local(CRYPTO_THREAD_LOCAL* key) {
    return pthread_getspecific(*key);
}
int CRYPTO_THREAD_set_local(CRYPTO_THREAD_LOCAL* key, void* value) {
    return pthread_setspecific(*key, value) == 0;
}
int CRYPTO_THREAD_cleanup_local(CRYPTO_THREAD_LOCAL* key) {
    return pthread_key_delete(*key) == 0;
}
CRYPTO_THREAD_ID CRYPTO_THREAD_get_current_id(void) {
    return pthread_self();
}
int CRYPTO_THREAD_compare_id(CRYPTO_THREAD_ID a, CRYPTO_THREAD_ID b) {
    return pthread_equal(a, b);
}

// An app of the Vita never forks.
int openssl_init_fork_handlers(void) {
    return 1;
}
int openssl_get_fork_id(void) {
    return 1;
}

}
