#include "KitchenStation.hpp"

/**
 * [SEMÁFORO CONTADOR - CONTROLE DE RECURSOS FINITOS]
 * Por que: O fogão possui um limite físico de `num_bocas` (2 vagas) disputado
 * simultaneamente pelas threads do Jogador e do Sous-Chef Bot.
 * Como: `m_sem_bocas` é inicializado com `num_bocas`. Cada entrada exige `wait()`
 * e cada retirada libera a vaga com `post()`, enquanto `m_mutex` protege o vetor.
 */
CookingStation::CookingStation(int num_bocas)
    : m_num_bocas(num_bocas),
      m_bocas(num_bocas),
      m_sem_bocas(num_bocas) {
    for (int i = 0; i < num_bocas; ++i) {
        m_bocas[i] = {i, false, CRU, 0};
    }
}

int CookingStation::iniciarCozimento() {
    // [PONTO DE BLOQUEIO] Se as 2 bocas estiverem ocupadas (sem == 0),
    // a thread chamadora dorme até que outra thread libere uma boca.
    m_sem_bocas.wait();

    // Seção crítica: busca o slot livre sem interferência de outra thread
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
    // [LIBERAÇÃO DE RECURSO] Realizada fora do mutex para acordar threads
    // bloqueadas em `iniciarCozimento()` sem contenção de lock.
    m_sem_bocas.post();
}

void CookingStation::tickCozimento() {
    // Executado periodicamente pela thread `t_fogao`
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
