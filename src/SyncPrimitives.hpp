#pragma once

#include <pthread.h>
#include <semaphore.h>
#include <stdexcept>

/**
 * [SINCRONIZAÇÃO - SEMÁFOROS POSIX]
 * Encapsula a estrutura nativa `sem_t` da biblioteca `<semaphore.h>` usando RAII.
 * Por que: Evita vazamento de descritores do kernel e garante destruição segura.
 * Como: Inicializa com `sem_init(pshared=0)` para sincronização entre threads do
 * mesmo processo e expõe operações atômicas P (`sem_wait`) e V (`sem_post`).
 */
class PosixSemaphore {
private:
    sem_t sem;

public:
    explicit PosixSemaphore(unsigned int valor_inicial) {
        if (sem_init(&sem, 0, valor_inicial) != 0) {
            throw std::runtime_error("Falha ao inicializar semaforo POSIX");
        }
    }

    ~PosixSemaphore() {
        sem_destroy(&sem);
    }

    // Operação P (down): decrementa; suspende a thread se o contador for 0
    void wait() { sem_wait(&sem); }

    // Operação V (up): incrementa; acorda uma thread bloqueada na fila do semáforo
    void post() { sem_post(&sem); }

    int getValue() {
        int val = 0;
        sem_getvalue(&sem, &val);
        return val;
    }

    PosixSemaphore(const PosixSemaphore&) = delete;
    PosixSemaphore& operator=(const PosixSemaphore&) = delete;
};

/**
 * [EXCLUSÃO MÚTUA - MUTEX POSIX]
 * Encapsula `pthread_mutex_t` para proteger seções críticas compartilhadas
 * entre as 5 threads concorrentes contra condições de corrida (race conditions).
 */
class PosixMutex {
private:
    pthread_mutex_t mtx;

public:
    PosixMutex() {
        if (pthread_mutex_init(&mtx, nullptr) != 0) {
            throw std::runtime_error("Falha ao inicializar mutex POSIX");
        }
    }

    ~PosixMutex() {
        pthread_mutex_destroy(&mtx);
    }

    void lock() { pthread_mutex_lock(&mtx); }
    void unlock() { pthread_mutex_unlock(&mtx); }

    PosixMutex(const PosixMutex&) = delete;
    PosixMutex& operator=(const PosixMutex&) = delete;
};

// Garante o desbloqueio automático do mutex ao sair do escopo (prevenção de deadlock)
class ScopedLock {
private:
    PosixMutex& m_mtx;

public:
    explicit ScopedLock(PosixMutex& mtx) : m_mtx(mtx) { m_mtx.lock(); }
    ~ScopedLock() { m_mtx.unlock(); }
};
