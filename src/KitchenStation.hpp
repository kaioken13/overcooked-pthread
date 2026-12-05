#pragma once

#include "SyncPrimitives.hpp"
#include <vector>

enum EstadoAlimento { CRU, COZINHANDO, PRONTO, QUEIMADO };

struct SlotFogao {
    int id_slot;
    bool ocupado;
    EstadoAlimento estado;
    int progresso_segundos;
};

class CookingStation {
private:
    int m_num_bocas;
    std::vector<SlotFogao> m_bocas;
    PosixSemaphore m_sem_bocas; // Inicia com m_num_bocas
    PosixMutex m_mutex;

public:
    explicit CookingStation(int num_bocas)
        : m_num_bocas(num_bocas),
          m_bocas(num_bocas),
          m_sem_bocas(num_bocas) {
        for (int i = 0; i < num_bocas; ++i) {
            m_bocas[i] = {i, false, CRU, 0};
        }
    }
        int getSemBocasLivre() {
            return m_sem_bocas.getValue();
        }

    // Tenta ocupar uma boca de fogão
    int iniciarCozimento() {
        m_sem_bocas.wait(); // Aguarda se todas as bocas estiverem ocupadas

        ScopedLock lock(m_mutex);
        for (int i = 0; i < m_num_bocas; ++i) {
            if (!m_bocas[i].ocupado) {
                m_bocas[i].ocupado = true;
                m_bocas[i].estado = COZINHANDO;
                m_bocas[i].progresso_segundos = 0;
                return i;
            }
        }
        return -1;
    }

    // Liberta a boca do fogão ao retirar o item
    void retirarDoFogao(int slot_id) {
        {
            ScopedLock lock(m_mutex);
            if (slot_id >= 0 && slot_id < m_num_bocas && m_bocas[slot_id].ocupado) {
                m_bocas[slot_id].ocupado = false;
                m_bocas[slot_id].estado = CRU;
                m_bocas[slot_id].progresso_segundos = 0;
            }
        }
        m_sem_bocas.post(); // Liberta o recurso
    }

    // Atualizado pela thread de fundo do fogão (timer)
    void tickCozimento() {
        ScopedLock lock(m_mutex);
        for (auto& boca : m_bocas) {
            if (boca.ocupado) {
                boca.progresso_segundos++;
                if (boca.progresso_segundos >= 10) {
                    boca.estado = QUEIMADO;
                } else if (boca.progresso_segundos >= 5) {
                    boca.estado = PRONTO;
                }
            }
        }
    }

    std::vector<SlotFogao> getEstadoSlots() {
        ScopedLock lock(m_mutex);
        return m_bocas;
    }
};
