#include "KitchenStation.hpp"
#include "OrderQueue.hpp"
#include "SyncPrimitives.hpp"

#include <atomic>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <iostream>
#include <string>
#include <termios.h>
#include <unistd.h>
#include <vector>

constexpr int NUM_BOCAS_FOGAO = 2;
constexpr int CAPACIDADE_BALCAO = 3;
constexpr int DURACAO_PARTIDA_SEG = 90;

struct GameState {
    std::atomic<bool> rodando{true};
    int tempo_restante = DURACAO_PARTIDA_SEG;
    int pontuacao = 0;
    int pratos_entregues = 0;
    int pratos_perdidos = 0;

    // Chef 1: Jogador Humano (@)
    int chef_x = 3;
    int chef_y = 2;
    std::string mao_chef = "VAZIO";

    // Chef 2: Sous-Chef Autônomo (&) - Thread concorrente disputando recursos
    int bot_x = 6;
    int bot_y = 3;
    std::string mao_bot = "VAZIO";
    std::string status_bot = "INICIANDO";

    // Fila de pedidos dos clientes
    std::vector<ItemPedido> pedidos_ativos;
    int proximo_id_pedido = 1;

    // Log de eventos de concorrência para visualização em tempo real
    std::deque<std::string> logs_so;

    // Primitivas de Sincronização POSIX
    PosixMutex mutex_estado; // Protege coordenadas, inventários, fila de pedidos e logs
    CookingStation fogao{NUM_BOCAS_FOGAO};      // Semáforo contador (2 bocas)
    DeliveryCounter balcao{CAPACIDADE_BALCAO};  // Produtor-Consumidor (buffer 3)

    void registrarLog(const std::string& msg) {
        // Deve ser chamado com mutex_estado travado ou em helper dedicado
        logs_so.push_back(msg);
        if (logs_so.size() > 5) {
            logs_so.pop_front();
        }
    }
};

struct TerminalGuard {
    termios orig_termios;
    TerminalGuard() {
        tcgetattr(STDIN_FILENO, &orig_termios);
        termios raw = orig_termios;
        raw.c_lflag &= ~(ECHO | ICANON);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
        std::cout << "\033[?25l";
    }
    ~TerminalGuard() {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        std::cout << "\033[?25h\033[0m\n";
    }
};

// ============================================================================
// THREAD 1: Temporizador do Fogão
// Atualiza continuamente o progresso de cozimento das bocas ocupadas.
// ============================================================================
void* rotina_fogao(void* arg) {
    auto* state = static_cast<GameState*>(arg);
    while (state->rodando) {
        sleep(1);
        if (!state->rodando) break;
        state->fogao.tickCozimento();
    }
    return nullptr;
}

// ============================================================================
// THREAD 2: Clientes (Geração de Pedidos + Lado CONSUMIDOR do Balcão)
// ============================================================================
void* rotina_clientes(void* arg) {
    auto* state = static_cast<GameState*>(arg);
    int tick = 0;

    while (state->rodando) {
        sleep(1);
        if (!state->rodando) break;

        {
            ScopedLock lock(state->mutex_estado);
            state->tempo_restante--;
            if (state->tempo_restante <= 0) {
                state->rodando = false;
                break;
            }

            // Gera pedido a cada 7s (alternando 1: Hamburguer e 2: Salada)
            if (tick % 7 == 0 && state->pedidos_ativos.size() < 4) {
                int tipo = (state->proximo_id_pedido % 2 == 0) ? 2 : 1;
                state->pedidos_ativos.push_back({state->proximo_id_pedido++, tipo, 30});
            }
            tick++;

            // Atualiza paciência dos pedidos
            for (auto it = state->pedidos_ativos.begin(); it != state->pedidos_ativos.end();) {
                it->tempo_expiracao--;
                if (it->tempo_expiracao <= 0) {
                    state->pratos_perdidos++;
                    state->pontuacao -= 5;
                    state->registrarLog("[CLIENTES] Pedido #" + std::to_string(it->id) + " expirou!");
                    it = state->pedidos_ativos.erase(it);
                } else {
                    ++it;
                }
            }
        }

        // CONSUMIDOR: Se houver prato pronto no balcão, consome via sem_wait(&sem_cheios)
        if (state->balcao.getOcupacao() > 0) {
            ItemPedido prato = state->balcao.retirarPrato();
            ScopedLock lock(state->mutex_estado);

            // Procura pedido compatível com o prato entregue
            bool casou = false;
            for (auto it = state->pedidos_ativos.begin(); it != state->pedidos_ativos.end(); ++it) {
                if (it->tipo_prato == prato.tipo_prato) {
                    state->registrarLog("[CONSUMIDOR] sem_wait(cheios) -> Entregue Pedido #" +
                                        std::to_string(it->id));
                    state->pedidos_ativos.erase(it);
                    state->pontuacao += 25;
                    state->pratos_entregues++;
                    casou = true;
                    break;
                }
            }
            if (!casou) {
                state->registrarLog("[CONSUMIDOR] Prato avulso retirado (+10 pts)");
                state->pontuacao += 10;
                state->pratos_entregues++;
            }
        }
    }
    return nullptr;
}

// ============================================================================
// THREAD 3: Sous-Chef Bot (Thread Concorrente disputando Fogão e Balcão)
// ============================================================================
void* rotina_sous_chef(void* arg) {
    auto* state = static_cast<GameState*>(arg);
    int meu_slot_fogao = -1;

    auto moverPara = [&](int alvo_x, int alvo_y) {
        while (state->rodando) {
            {
                ScopedLock lock(state->mutex_estado);
                if (state->bot_x == alvo_x && state->bot_y == alvo_y) return;
                if (state->bot_x < alvo_x) state->bot_x++;
                else if (state->bot_x > alvo_x) state->bot_x--;
                else if (state->bot_y < alvo_y) state->bot_y++;
                else if (state->bot_y > alvo_y) state->bot_y--;
            }
            usleep(350000); // Velocidade do bot
        }
    };

    while (state->rodando) {
        // 1. Vai até a geladeira (x=1, y=2) pegar carne crua
        {
            ScopedLock lock(state->mutex_estado);
            state->status_bot = "INDO_GELADEIRA";
        }
        moverPara(1, 2);
        if (!state->rodando) break;

        {
            ScopedLock lock(state->mutex_estado);
            state->mao_bot = "CARNE_CRUA";
            state->status_bot = "INDO_FOGAO";
        }

        // 2. Vai até o fogão (x=5, y=1) e disputa uma boca via sem_wait(&sem_bocas)
        moverPara(5, 1);
        if (!state->rodando) break;

        {
            ScopedLock lock(state->mutex_estado);
            state->status_bot = "AGUARDANDO_SEM_FOGAO";
            state->registrarLog("[BOT] Tentando sem_wait(sem_fogao)...");
        }

        // BLOQUEIO REAL DE SEMÁFORO: Se o jogador ocupou as 2 bocas, o bot trava aqui!
        meu_slot_fogao = state->fogao.iniciarCozimento();
        if (!state->rodando) break;

        {
            ScopedLock lock(state->mutex_estado);
            state->mao_bot = "VAZIO";
            state->status_bot = "COZINHANDO_SLOT_" + std::to_string(meu_slot_fogao);
            state->registrarLog("[BOT] Adquiriu boca #" + std::to_string(meu_slot_fogao));
        }

        // 3. Aguarda a carne ficar pronta (5s) sem queimar
        while (state->rodando) {
            auto slots = state->fogao.getEstadoSlots();
            if (meu_slot_fogao >= 0 && slots[meu_slot_fogao].estado == PRONTO) {
                state->fogao.retirarDoFogao(meu_slot_fogao); // sem_post(&sem_bocas)
                ScopedLock lock(state->mutex_estado);
                state->mao_bot = "CARNE_PRONTA";
                state->registrarLog("[BOT] sem_post(sem_fogao) -> Retirou carne");
                break;
            }
            usleep(200000);
        }

        // 4. Vai para montagem (x=5, y=4)
        {
            ScopedLock lock(state->mutex_estado);
            state->status_bot = "MONTANDO";
        }
        moverPara(5, 4);
        if (!state->rodando) break;

        {
            ScopedLock lock(state->mutex_estado);
            state->mao_bot = "HAMBURGUER";
            state->status_bot = "INDO_BALCAO";
        }

        // 5. Deposita no balcão de entrega (PRODUTOR: sem_wait(vazios) -> sem_post(cheios))
        moverPara(8, 2);
        if (!state->rodando) break;

        {
            ScopedLock lock(state->mutex_estado);
            state->status_bot = "AGUARDANDO_SEM_BALCAO";
        }
        state->balcao.depositarPrato({0, 1, 0}); // Tipo 1: Hamburguer

        {
            ScopedLock lock(state->mutex_estado);
            state->mao_bot = "VAZIO";
            state->registrarLog("[BOT PRODUTOR] Deposito no balcao (sem_post)");
        }
        sleep(1);
    }
    return nullptr;
}

// ============================================================================
// THREAD 4: Input do Jogador Humano (@)
// ============================================================================
void* rotina_input(void* arg) {
    auto* state = static_cast<GameState*>(arg);

    while (state->rodando) {
        char c = 0;
        if (read(STDIN_FILENO, &c, 1) > 0) {
            if (c == 'q' || c == 'Q') {
                state->rodando = false;
                break;
            }

            // Movimentação protegida por mutex_estado
            if (c == 'w' || c == 'W' || c == 's' || c == 'S' ||
                c == 'a' || c == 'A' || c == 'd' || c == 'D') {
                ScopedLock lock(state->mutex_estado);
                if ((c == 'w' || c == 'W') && state->chef_y > 1) state->chef_y--;
                if ((c == 's' || c == 'S') && state->chef_y < 4) state->chef_y++;
                if ((c == 'a' || c == 'A') && state->chef_x > 1) state->chef_x--;
                if ((c == 'd' || c == 'D') && state->chef_x < 8) state->chef_x++;
            }

            // Interação com estações (Espaço ou E)
            if (c == ' ' || c == 'e' || c == 'E') {
                int cx, cy;
                std::string mao;
                {
                    ScopedLock lock(state->mutex_estado);
                    cx = state->chef_x;
                    cy = state->chef_y;
                    mao = state->mao_chef;
                }

                // Estação Esquerda Superior (x=1, y=1..2): Geladeira (Carne)
                if (cx == 1 && cy <= 2 && mao == "VAZIO") {
                    ScopedLock lock(state->mutex_estado);
                    state->mao_chef = "CARNE_CRUA";
                }
                // Estação Esquerda Inferior (x=1, y=3..4): Hortifruti (Alface para Salada)
                else if (cx == 1 && cy >= 3 && mao == "VAZIO") {
                    ScopedLock lock(state->mutex_estado);
                    state->mao_chef = "ALFACE";
                }
                // Estação Topo (y=1): Fogão (Semáforo Contador de 2 bocas)
                else if (cy == 1) {
                    if (mao == "CARNE_CRUA") {
                        // Verifica se há vaga antes de chamar wait() para não travar a thread de input
                        if (state->fogao.getSemBocasLivre() > 0) {
                            int slot = state->fogao.iniciarCozimento(); // sem_wait(&sem_bocas)
                            ScopedLock lock(state->mutex_estado);
                            state->mao_chef = "VAZIO";
                            state->registrarLog("[PLAYER] sem_wait(fogao) -> Boca #" + std::to_string(slot));
                        } else {
                            ScopedLock lock(state->mutex_estado);
                            state->registrarLog("[PLAYER] Fogao CHEIO! (sem_bocas == 0)");
                        }
                    } else if (mao == "VAZIO") {
                        auto slots = state->fogao.getEstadoSlots();
                        for (const auto& s : slots) {
                            if (s.ocupado && (s.estado == PRONTO || s.estado == QUEIMADO)) {
                                state->fogao.retirarDoFogao(s.id_slot); // sem_post(&sem_bocas)
                                ScopedLock lock(state->mutex_estado);
                                state->mao_chef = (s.estado == PRONTO) ? "CARNE_PRONTA" : "VAZIO";
                                state->registrarLog("[PLAYER] sem_post(fogao) -> Liberou Boca #" +
                                                    std::to_string(s.id_slot));
                                break;
                            }
                        }
                    }
                }
                // Estação Base (y=4): Bancada de Montagem / Corte
                else if (cy == 4) {
                    ScopedLock lock(state->mutex_estado);
                    if (mao == "CARNE_PRONTA") {
                        state->mao_chef = "HAMBURGUER";
                    } else if (mao == "ALFACE") {
                        state->mao_chef = "SALADA";
                    }
                }
                // Estação Direita (x=8): Balcão de Entrega (Produtor)
                else if (cx == 8 && (mao == "HAMBURGUER" || mao == "SALADA")) {
                    if (state->balcao.getSemVazios() > 0) {
                        int tipo_prato = (mao == "HAMBURGUER") ? 1 : 2;
                        state->balcao.depositarPrato({0, tipo_prato, 0}); // sem_wait(vazios) + sem_post(cheios)
                        ScopedLock lock(state->mutex_estado);
                        state->mao_chef = "VAZIO";
                        state->registrarLog("[PLAYER PRODUTOR] Entregou " + mao + " no balcao");
                    } else {
                        ScopedLock lock(state->mutex_estado);
                        state->registrarLog("[PLAYER] Balcao CHEIO! (sem_vazios == 0)");
                    }
                }
            }
        }
        usleep(20000);
    }
    return nullptr;
}

// ============================================================================
// THREAD 5: Renderização da Interface e Telemetria dos Semáforos
// ============================================================================
void* rotina_render(void* arg) {
    auto* state = static_cast<GameState*>(arg);

    while (state->rodando) {
        std::string frame = "\033[H\033[2J";

        int tempo, pontos, entregues, perdidos, cx, cy, bx, by;
        std::string mao_p, mao_b, status_b;
        std::vector<ItemPedido> pedidos;
        std::deque<std::string> logs;

        {
            ScopedLock lock(state->mutex_estado);
            tempo = state->tempo_restante;
            pontos = state->pontuacao;
            entregues = state->pratos_entregues;
            perdidos = state->pratos_perdidos;
            cx = state->chef_x;
            cy = state->chef_y;
            bx = state->bot_x;
            by = state->bot_y;
            mao_p = state->mao_chef;
            mao_b = state->mao_bot;
            status_b = state->status_bot;
            pedidos = state->pedidos_ativos;
            logs = state->logs_so;
        }

        auto slots_fogao = state->fogao.getEstadoSlots();
        int sem_bocas = state->fogao.getSemBocasLivre();
        int sem_vazios = state->balcao.getSemVazios();
        int sem_cheios = state->balcao.getSemCheios();

        frame += "====================================================================\n";
        frame += "  OVERCOOKED-PTHREAD | SSC0140 - Sistemas Operacionais I (ICMC-USP)\n";
        frame += "====================================================================\n";
        frame += "Tempo: " + std::to_string(tempo) + "s | Pontos: " + std::to_string(pontos) +
                 " | Entregues: " + std::to_string(entregues) +
                 " | Perdidos: " + std::to_string(perdidos) + "\n";
        frame += "\033[33mChef Player (@)\033[0m: [" + mao_p + "]   |   " +
                 "\033[36mSous-Chef Bot (&)\033[0m: [" + mao_b + "] (" + status_b + ")\n\n";

        // Painel de Semáforos POSIX em tempo real
        frame += "[ESTADO DOS SEMAFOROS POSIX (sem_getvalue)]\n";
        frame += "  sem_fogao (livres): " + std::to_string(sem_bocas) + "/" + std::to_string(NUM_BOCAS_FOGAO) + " -> ";
        for (const auto& s : slots_fogao) {
            if (!s.ocupado) frame += "[LIVRE] ";
            else if (s.estado == COZINHANDO) frame += "[COZINHANDO " + std::to_string(s.progresso_segundos) + "s/5s] ";
            else if (s.estado == PRONTO) frame += "[\033[32mPRONTO!\033[0m] ";
            else frame += "[\033[31mQUEIMADO!\033[0m] ";
        }
        frame += "\n  Produtor-Consumidor Balcao -> sem_vazios: " + std::to_string(sem_vazios) +
                 " | sem_cheios: " + std::to_string(sem_cheios) + "\n\n";

        // Mapa da Cozinha
        frame += "                 [  F O G A O  ] (y=1)\n";
        for (int y = 1; y <= 4; ++y) {
            if (y == 1) frame += "[GELADEIRA Carne] ";
            else if (y == 3) frame += "[HORTIFRUTI Alfc] ";
            else frame += "                  ";

            for (int x = 1; x <= 8; ++x) {
                if (x == cx && y == cy && x == bx && y == by) frame += "\033[35m# \033[0m";
                else if (x == cx && y == cy) frame += "\033[33m@ \033[0m";
                else if (x == bx && y == by) frame += "\033[36m& \033[0m";
                else frame += ". ";
            }

            if (y == 2) frame += " [BALCAO ENTREGA] (x=8)\n";
            else frame += "\n";
        }
        frame += "                 [ M O N T A G E M ] (y=4)\n\n";

        // Pedidos Ativos
        frame += "[FILA DE PEDIDOS DOS CLIENTES]\n";
        if (pedidos.empty()) {
            frame += "  Aguardando clientes...\n";
        } else {
            for (const auto& p : pedidos) {
                std::string nome = (p.tipo_prato == 1) ? "Hamburguer (Carne->Fogao->Montagem)" : "Salada (Alface->Montagem)";
                frame += "  -> Pedido #" + std::to_string(p.id) + ": " + nome +
                         " | Expira: " + std::to_string(p.tempo_expiracao) + "s\n";
            }
        }

        // Logs de Sincronização (Excelente para o vídeo de apresentação!)
        frame += "\n[LOG DE EVENTOS DE SINCRONIZACAO (THREADS & SEMAFOROS)]\n";
        for (const auto& l : logs) {
            frame += "  " + l + "\n";
        }

        frame += "\nControles: [WASD] Mover | [E / Espaco] Interagir | [Q] Sair\n";

        std::cout << frame << std::flush;
        usleep(66000);
    }
    return nullptr;
}

int main() {
    TerminalGuard term_guard;
    GameState state;

    // Criação das 5 Threads POSIX concorrentes
    pthread_t t_fogao, t_clientes, t_bot, t_input, t_render;

    pthread_create(&t_fogao, nullptr, rotina_fogao, &state);
    pthread_create(&t_clientes, nullptr, rotina_clientes, &state);
    pthread_create(&t_bot, nullptr, rotina_sous_chef, &state);
    pthread_create(&t_input, nullptr, rotina_input, &state);
    pthread_create(&t_render, nullptr, rotina_render, &state);

    // Aguarda encerramento pelo jogador ('Q') ou fim do tempo
    pthread_join(t_input, nullptr);
    state.rodando = false;

    // Aguarda término limpo de todas as threads trabalhadoras
    pthread_join(t_fogao, nullptr);
    pthread_join(t_clientes, nullptr);
    pthread_join(t_bot, nullptr);
    pthread_join(t_render, nullptr);

    std::cout << "\033[H\033[2J=== FIM DE EXPEDIENTE NO OVERCOOKED-PTHREAD ===\n";
    std::cout << "Pontuacao Final: " << state.pontuacao
              << " | Pratos Entregues: " << state.pratos_entregues
              << " | Perdidos: " << state.pratos_perdidos << "\n";
    return 0;
}
