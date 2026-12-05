#include "KitchenStation.hpp"

CookingStation::CookingStation(int num_bocas)
    : m_num_bocas(num_bocas),
      m_bocas(num_bocas),
      m_sem_bocas(num_bocas) {
    for (int i = 0; i < num_bocas; ++i) {
        m_bocas[i] = {i, false, CRU, 0};
    }
}

int CookingStation::iniciarCozimento() {
    m_sem_bocas.wait(); // Decrementa semáforo de bocas livres; bloqueia se == 0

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

void CookingStation::retirarDoFogao(int slot_id) {
    {
        ScopedLock lock(m_mutex);
        if (slot_id >= 0 && slot_id < m_num_bocas && m_bocas[slot_id].ocupado) {
            m_bocas[slot_id].ocupado = false;
            m_bocas[slot_id].estado = CRU;
            m_bocas[slot_id].progresso_segundos = 0;
        }
    }
    m_sem_bocas.post(); // Devolve recurso ao semáforo
}

void CookingStation::tickCozimento() {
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

std::vector<SlotFogao> CookingStation::getEstadoSlots() {
    ScopedLock lock(m_mutex);
    return m_bocas;
}

int CookingStation::getSemBocasLivre() {
    return m_sem_bocas.getValue();
}
