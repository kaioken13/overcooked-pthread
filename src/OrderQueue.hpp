#pragma once

#include "SyncPrimitives.hpp"
#include <vector>

struct ItemPedido {
    int id;
    int tipo_prato;      // 1: Hamburguer, 2: Salada
    int tempo_expiracao; // Em segundos
};

class DeliveryCounter {
private:
    int m_capacidade;
    std::vector<ItemPedido> m_buffer;
    int m_inicio;
    int m_fim;
    int m_tamanho;

    PosixSemaphore m_sem_vazios; // Controla vagas disponíveis
    PosixSemaphore m_sem_cheios; // Controla itens prontos
    PosixMutex m_mutex;          // Protege o acesso ao array circular

public:
    explicit DeliveryCounter(int capacidade)
        : m_capacidade(capacidade),
          m_buffer(capacidade),
          m_inicio(0),
          m_fim(0),
          m_tamanho(0),
          m_sem_vazios(capacidade),
          m_sem_cheios(0) {}

    // Executado pela thread do Jogador ou Bot (Produtor)
    void depositarPrato(const ItemPedido& item) {
        m_sem_vazios.wait(); // Bloqueia se o balcão estiver lotado

        {
            ScopedLock lock(m_mutex);
            m_buffer[m_fim] = item;
            m_fim = (m_fim + 1) % m_capacidade;
            m_tamanho++;
        }

        m_sem_cheios.post(); // Notifica clientes que há um prato disponível
    }

    // Executado pela thread de Clientes (Consumidor)
    ItemPedido retirarPrato() {
        m_sem_cheios.wait(); // Bloqueia se o balcão estiver vazio

        ItemPedido item;
        {
            ScopedLock lock(m_mutex);
            item = m_buffer[m_inicio];
            m_inicio = (m_inicio + 1) % m_capacidade;
            m_tamanho--;
        }

        m_sem_vazios.post(); // Liberta vaga no balcão
        return item;
    }

    int getOcupacao() {
        ScopedLock lock(m_mutex);
        return m_tamanho;
    }

    int getSemVazios() { return m_sem_vazios.getValue(); }
    int getSemCheios() { return m_sem_cheios.getValue(); }
};
