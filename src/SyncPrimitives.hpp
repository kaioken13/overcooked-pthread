#pragma once

#include <pthread.h>
#include <semaphore.h>
#include <stdexcept>

// Wrapper RAII para semáforos POSIX (semaphore.h)
class PosixSemaphore {
private:
    sem_t sem;

public:
    explicit PosixSemaphore(unsigned int valor_inicial) {
        // pshared = 0 indica compartilhamento entre threads do mesmo processo
        if (sem_init(&sem, 0, valor_inicial) != 0) {
            throw std::runtime_error("Falha ao inicializar semaforo POSIX");
        }
    }

    ~PosixSemaphore() {
        sem_destroy(&sem);
    }

    // Operação P (down): decrementa o semáforo; bloqueia a thread se valor == 0
    void wait() {
        sem_wait(&sem);
    }

    // Operação V (up): incrementa o semáforo; acorda uma thread bloqueada se houver
    void post() {
        sem_post(&sem);
    }

    // Consulta o valor atual do contador do semáforo para telemetria na UI
    int getValue() {
        int val = 0;
        sem_getvalue(&sem, &val);
        return val;
    }

    PosixSemaphore(const PosixSemaphore&) = delete;
    PosixSemaphore& operator=(const PosixSemaphore&) = delete;
};

// Wrapper RAII para Mutex POSIX (pthread_mutex_t)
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

    void lock() {
        pthread_mutex_lock(&mtx);
    }

    void unlock() {
        pthread_mutex_unlock(&mtx);
    }

    PosixMutex(const PosixMutex&) = delete;
    PosixMutex& operator=(const PosixMutex&) = delete;
};

class ScopedLock {
private:
    PosixMutex& m_mtx;

public:
    explicit ScopedLock(PosixMutex& mtx) : m_mtx(mtx) {
        m_mtx.lock();
    }

    ~ScopedLock() {
        m_mtx.unlock();
    }
};
