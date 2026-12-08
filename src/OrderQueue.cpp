#include "OrderQueue.hpp"

/**
 * [PROBLEMA PRODUTOR-CONSUMIDOR - BUFFER CIRCULAR LIMITADO]
 * Por que: Sincronizar a entrega de pratos prontos (produzidos por Jogador e Bot)
 * com a retirada pelos Clientes (thread `t_clientes`) em um balcão de capacidade finita.
 * Como:
 *  - `m_sem_vazios` inicia com `capacidade` (3 vagas livres).
 *  - `m_sem_cheios` inicia com 0 (nenhum prato pronto).
 *  - `m_mutex` garante exclusão mútua nos índices `m_inicio` e `m_fim` do vetor.
 */
DeliveryCounter::DeliveryCounter(int capacidade)
    : m_capacidade(capacidade),
      m_buffer(capacidade),
      m_inicio(0),
      m_fim(0),
      m_tamanho(0),
      m_sem_vazios(capacidade),
      m_sem_cheios(0) {}

// Lado PRODUTOR (executado pelas threads `t_input` e `t_bot`)
void DeliveryCounter::depositarPrato(const ItemPedido& item) {
    m_sem_vazios.wait(); // Aguarda vaga disponível no balcão

    {
        ScopedLock lock(m_mutex);
        m_buffer[m_fim] = item;
        m_fim = (m_fim + 1) % m_capacidade;
        m_tamanho++;
    }

    m_sem_cheios.post(); // Sinaliza ao consumidor que há um novo prato pronto
}

// Lado CONSUMIDOR (executado pela thread `t_clientes`)
ItemPedido DeliveryCounter::retirarPrato() {
    m_sem_cheios.wait(); // Aguarda haver pelo menos 1 prato no balcão

    ItemPedido item;
    {
        ScopedLock lock(m_mutex);
        item = m_buffer[m_inicio];
        m_inicio = (m_inicio + 1) % m_capacidade;
        m_tamanho--;
    }

    m_sem_vazios.post(); // Libera uma vaga no balcão para os produtores
    return item;
}

int DeliveryCounter::getOcupacao() {
    ScopedLock lock(m_mutex);
    return m_tamanho;
}

int DeliveryCounter::getSemVazios() {
    return m_sem_vazios.getValue();
}

int DeliveryCounter::getSemCheios() {
    return m_sem_cheios.getValue();
}
