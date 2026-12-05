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

    PosixSemaphore m_sem_vazios;
    PosixSemaphore m_sem_cheios;
    PosixMutex m_mutex;

public:
    explicit DeliveryCounter(int capacidade);

    void depositarPrato(const ItemPedido& item);
    ItemPedido retirarPrato();

    int getOcupacao();
    int getSemVazios();
    int getSemCheios();
};
