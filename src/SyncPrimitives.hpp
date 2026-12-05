#pragma once

#include <pthread.h>
#include <semaphore.h>
#include <stdexcept>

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

    void wait() { sem_wait(&sem); }
    void post() { sem_post(&sem); }

    int getValue() {
        int val = 0;
        sem_getvalue(&sem, &val);
        return val;
    }

    PosixSemaphore(const PosixSemaphore&) = delete;
    PosixSemaphore& operator=(const PosixSemaphore&) = delete;
};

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

class ScopedLock {
private:
    PosixMutex& m_mtx;

public:
    explicit ScopedLock(PosixMutex& mtx) : m_mtx(mtx) { m_mtx.lock(); }
    ~ScopedLock() { m_mtx.unlock(); }
};
