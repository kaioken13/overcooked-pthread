#pragma once

#include "KitchenStation.hpp"
#include "OrderQueue.hpp"
#include "SyncPrimitives.hpp"

#include <atomic>
#include <deque>
#include <string>
#include <vector>

constexpr int NUM_BOCAS_FOGAO = 2;
constexpr int CAPACIDADE_BALCAO = 3;
constexpr int DURACAO_PARTIDA_SEG = 90;

class GameEngine {
private:
    std::atomic<bool> m_rodando{true};
    int m_tempo_restante = DURACAO_PARTIDA_SEG;
    int m_pontuacao = 0;
    int m_pratos_entregues = 0;
    int m_pratos_perdidos = 0;

    // Chef 1: Jogador Humano (@)
    int m_chef_x = 3;
    int m_chef_y = 2;
    std::string m_mao_chef = "VAZIO";

    // Chef 2: Sous-Chef Bot (&)
    int m_bot_x = 6;
    int m_bot_y = 3;
    std::string m_mao_bot = "VAZIO";
    std::string m_status_bot = "INICIANDO";

    std::vector<ItemPedido> m_pedidos_ativos;
    int m_proximo_id_pedido = 1;
    std::deque<std::string> m_logs_so;

    PosixMutex m_mutex_estado;
    CookingStation m_fogao{NUM_BOCAS_FOGAO};
    DeliveryCounter m_balcao{CAPACIDADE_BALCAO};

    void registrarLog(const std::string& msg);
    void moverBotPara(int alvo_x, int alvo_y);

    // Métodos executados por cada thread POSIX
    void loopFogao();
    void loopClientes();
    void loopSousChef();
    void loopInput();
    void loopRender();

    // Pontos de entrada estáticos compatíveis com pthread_create
    static void* entryFogao(void* arg);
    static void* entryClientes(void* arg);
    static void* entrySousChef(void* arg);
    static void* entryInput(void* arg);
    static void* entryRender(void* arg);

public:
    GameEngine() = default;
    void iniciar();
};
