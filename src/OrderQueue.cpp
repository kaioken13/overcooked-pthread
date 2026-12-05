#include "OrderQueue.hpp"

DeliveryCounter::DeliveryCounter(int capacidade)
    : m_capacidade(capacidade),
      m_buffer(capacidade),
      m_inicio(0),
      m_fim(0),
      m_tamanho(0),
      m_sem_vazios(capacidade),
      m_sem_cheios(0) {}

void DeliveryCounter::depositarPrato(const ItemPedido& item) {
    m_sem_vazios.wait(); // Bloqueia produtor se balcão estiver cheio

    {
        ScopedLock lock(m_mutex);
        m_buffer[m_fim] = item;
        m_fim = (m_fim + 1) % m_capacidade;
        m_tamanho++;
    }

    m_sem_cheios.post(); // Sinaliza consumidor que há prato disponível
}

ItemPedido DeliveryCounter::retirarPrato() {
    m_sem_cheios.wait(); // Bloqueia consumidor se balcão estiver vazio

    ItemPedido item;
    {
        ScopedLock lock(m_mutex);
        item = m_buffer[m_inicio];
        m_inicio = (m_inicio + 1) % m_capacidade;
        m_tamanho--;
    }

    m_sem_vazios.post(); // Libera vaga no buffer circular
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
