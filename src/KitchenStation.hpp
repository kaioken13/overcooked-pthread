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
    PosixSemaphore m_sem_bocas;
    PosixMutex m_mutex;

public:
    explicit CookingStation(int num_bocas);

    int iniciarCozimento();
    void retirarDoFogao(int slot_id);
    void tickCozimento();

    std::vector<SlotFogao> getEstadoSlots();
    int getSemBocasLivre();
};
