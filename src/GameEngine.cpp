#include "GameEngine.hpp"

#include <iostream>
#include <pthread.h>
#include <termios.h>
#include <unistd.h>

namespace {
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
} // namespace

void GameEngine::registrarLog(const std::string& msg) {
    m_logs_so.push_back(msg);
    if (m_logs_so.size() > 5) {
        m_logs_so.pop_front();
    }
}

void GameEngine::moverBotPara(int alvo_x, int alvo_y) {
    while (m_rodando) {
        {
            ScopedLock lock(m_mutex_estado);
            if (m_bot_x == alvo_x && m_bot_y == alvo_y) return;
            if (m_bot_x < alvo_x) m_bot_x++;
            else if (m_bot_x > alvo_x) m_bot_x--;
            else if (m_bot_y < alvo_y) m_bot_y++;
            else if (m_bot_y > alvo_y) m_bot_y--;
        }
        usleep(350000);
    }
}

void GameEngine::loopFogao() {
    while (m_rodando) {
        sleep(1);
        if (!m_rodando) break;
        m_fogao.tickCozimento();
    }
}

void GameEngine::loopClientes() {
    int tick = 0;
    while (m_rodando) {
        sleep(1);
        if (!m_rodando) break;

        {
            ScopedLock lock(m_mutex_estado);
            m_tempo_restante--;
            if (m_tempo_restante <= 0) {
                m_rodando = false;
                break;
            }

            if (tick % 7 == 0 && m_pedidos_ativos.size() < 4) {
                int tipo = (m_proximo_id_pedido % 2 == 0) ? 2 : 1;
                m_pedidos_ativos.push_back({m_proximo_id_pedido++, tipo, 30});
            }
            tick++;

            for (auto it = m_pedidos_ativos.begin(); it != m_pedidos_ativos.end();) {
                it->tempo_expiracao--;
                if (it->tempo_expiracao <= 0) {
                    m_pratos_perdidos++;
                    m_pontuacao -= 5;
                    registrarLog("[CLIENTES] Pedido #" + std::to_string(it->id) + " expirou!");
                    it = m_pedidos_ativos.erase(it);
                } else {
                    ++it;
                }
            }
        }

        if (m_balcao.getOcupacao() > 0) {
            ItemPedido prato = m_balcao.retirarPrato(); // sem_wait(&sem_cheios)
            ScopedLock lock(m_mutex_estado);

            bool casou = false;
            for (auto it = m_pedidos_ativos.begin(); it != m_pedidos_ativos.end(); ++it) {
                if (it->tipo_prato == prato.tipo_prato) {
                    registrarLog("[CONSUMIDOR] sem_wait(cheios) -> Entregue Pedido #" +
                                 std::to_string(it->id));
                    m_pedidos_ativos.erase(it);
                    m_pontuacao += 25;
                    m_pratos_entregues++;
                    casou = true;
                    break;
                }
            }
            if (!casou) {
                registrarLog("[CONSUMIDOR] Prato avulso retirado (+10 pts)");
                m_pontuacao += 10;
                m_pratos_entregues++;
            }
        }
    }
}

void GameEngine::loopSousChef() {
    while (m_rodando) {
        {
            ScopedLock lock(m_mutex_estado);
            m_status_bot = "INDO_GELADEIRA";
        }
        moverBotPara(1, 2);
        if (!m_rodando) break;

        {
            ScopedLock lock(m_mutex_estado);
            m_mao_bot = "CARNE_CRUA";
            m_status_bot = "INDO_FOGAO";
        }

        moverBotPara(5, 1);
        if (!m_rodando) break;

        {
            ScopedLock lock(m_mutex_estado);
            m_status_bot = "AGUARDANDO_SEM_FOGAO";
            registrarLog("[BOT] Tentando sem_wait(sem_fogao)...");
        }

        int meu_slot = m_fogao.iniciarCozimento(); // Bloqueia se fogão estiver lotado
        if (!m_rodando) break;

        {
            ScopedLock lock(m_mutex_estado);
            m_mao_bot = "VAZIO";
            m_status_bot = "COZINHANDO_SLOT_" + std::to_string(meu_slot);
            registrarLog("[BOT] Adquiriu boca #" + std::to_string(meu_slot));
        }

        while (m_rodando) {
            auto slots = m_fogao.getEstadoSlots();
            if (meu_slot >= 0 && slots[meu_slot].estado == PRONTO) {
                m_fogao.retirarDoFogao(meu_slot); // sem_post(&sem_bocas)
                ScopedLock lock(m_mutex_estado);
                m_mao_bot = "CARNE_PRONTA";
                registrarLog("[BOT] sem_post(sem_fogao) -> Retirou carne");
                break;
            }
            usleep(200000);
        }

        {
            ScopedLock lock(m_mutex_estado);
            m_status_bot = "MONTANDO";
        }
        moverBotPara(5, 4);
        if (!m_rodando) break;

        {
            ScopedLock lock(m_mutex_estado);
            m_mao_bot = "HAMBURGUER";
            m_status_bot = "INDO_BALCAO";
        }

        moverBotPara(8, 2);
        if (!m_rodando) break;

        {
            ScopedLock lock(m_mutex_estado);
            m_status_bot = "AGUARDANDO_SEM_BALCAO";
        }
        m_balcao.depositarPrato({0, 1, 0});

        {
            ScopedLock lock(m_mutex_estado);
            m_mao_bot = "VAZIO";
            registrarLog("[BOT PRODUTOR] Deposito no balcao (sem_post)");
        }
        sleep(1);
    }
}

void GameEngine::loopInput() {
    while (m_rodando) {
        char c = 0;
        if (read(STDIN_FILENO, &c, 1) > 0) {
            if (c == 'q' || c == 'Q') {
                m_rodando = false;
                break;
            }

            if (c == 'w' || c == 'W' || c == 's' || c == 'S' ||
                c == 'a' || c == 'A' || c == 'd' || c == 'D') {
                ScopedLock lock(m_mutex_estado);
                if ((c == 'w' || c == 'W') && m_chef_y > 1) m_chef_y--;
                if ((c == 's' || c == 'S') && m_chef_y < 4) m_chef_y++;
                if ((c == 'a' || c == 'A') && m_chef_x > 1) m_chef_x--;
                if ((c == 'd' || c == 'D') && m_chef_x < 8) m_chef_x++;
            }

            if (c == ' ' || c == 'e' || c == 'E') {
                int cx, cy;
                std::string mao;
                {
                    ScopedLock lock(m_mutex_estado);
                    cx = m_chef_x;
                    cy = m_chef_y;
                    mao = m_mao_chef;
                }

                if (cx == 1 && cy <= 2 && mao == "VAZIO") {
                    ScopedLock lock(m_mutex_estado);
                    m_mao_chef = "CARNE_CRUA";
                } else if (cx == 1 && cy >= 3 && mao == "VAZIO") {
                    ScopedLock lock(m_mutex_estado);
                    m_mao_chef = "ALFACE";
                } else if (cy == 1) {
                    if (mao == "CARNE_CRUA") {
                        if (m_fogao.getSemBocasLivre() > 0) {
                            int slot = m_fogao.iniciarCozimento();
                            ScopedLock lock(m_mutex_estado);
                            m_mao_chef = "VAZIO";
                            registrarLog("[PLAYER] sem_wait(fogao) -> Boca #" + std::to_string(slot));
                        } else {
                            ScopedLock lock(m_mutex_estado);
                            registrarLog("[PLAYER] Fogao CHEIO! (sem_bocas == 0)");
                        }
                    } else if (mao == "VAZIO") {
                        auto slots = m_fogao.getEstadoSlots();
                        for (const auto& s : slots) {
                            if (s.ocupado && (s.estado == PRONTO || s.estado == QUEIMADO)) {
                                m_fogao.retirarDoFogao(s.id_slot);
                                ScopedLock lock(m_mutex_estado);
                                m_mao_chef = (s.estado == PRONTO) ? "CARNE_PRONTA" : "VAZIO";
                                registrarLog("[PLAYER] sem_post(fogao) -> Liberou Boca #" +
                                             std::to_string(s.id_slot));
                                break;
                            }
                        }
                    }
                } else if (cy == 4) {
                    ScopedLock lock(m_mutex_estado);
                    if (mao == "CARNE_PRONTA") m_mao_chef = "HAMBURGUER";
                    else if (mao == "ALFACE") m_mao_chef = "SALADA";
                } else if (cx == 8 && (mao == "HAMBURGUER" || mao == "SALADA")) {
                    if (m_balcao.getSemVazios() > 0) {
                        int tipo_prato = (mao == "HAMBURGUER") ? 1 : 2;
                        m_balcao.depositarPrato({0, tipo_prato, 0});
                        ScopedLock lock(m_mutex_estado);
                        m_mao_chef = "VAZIO";
                        registrarLog("[PLAYER PRODUTOR] Entregou " + mao + " no balcao");
                    } else {
                        ScopedLock lock(m_mutex_estado);
                        registrarLog("[PLAYER] Balcao CHEIO! (sem_vazios == 0)");
                    }
                }
            }
        }
        usleep(20000);
    }
}

void GameEngine::loopRender() {
    while (m_rodando) {
        std::string frame = "\033[H\033[2J";

        int tempo, pontos, entregues, perdidos, cx, cy, bx, by;
        std::string mao_p, mao_b, status_b;
        std::vector<ItemPedido> pedidos;
        std::deque<std::string> logs;

        {
            ScopedLock lock(m_mutex_estado);
            tempo = m_tempo_restante;
            pontos = m_pontuacao;
            entregues = m_pratos_entregues;
            perdidos = m_pratos_perdidos;
            cx = m_chef_x;
            cy = m_chef_y;
            bx = m_bot_x;
            by = m_bot_y;
            mao_p = m_mao_chef;
            mao_b = m_mao_bot;
            status_b = m_status_bot;
            pedidos = m_pedidos_ativos;
            logs = m_logs_so;
        }

        auto slots_fogao = m_fogao.getEstadoSlots();
        int sem_bocas = m_fogao.getSemBocasLivre();
        int sem_vazios = m_balcao.getSemVazios();
        int sem_cheios = m_balcao.getSemCheios();

        frame += "====================================================================\n";
        frame += "  OVERCOOKED-PTHREAD | SSC0140 - Sistemas Operacionais I (ICMC-USP)\n";
        frame += "====================================================================\n";
        frame += "Tempo: " + std::to_string(tempo) + "s | Pontos: " + std::to_string(pontos) +
                 " | Entregues: " + std::to_string(entregues) +
                 " | Perdidos: " + std::to_string(perdidos) + "\n";
        frame += "\033[33mChef Player (@)\033[0m: [" + mao_p + "]   |   " +
                 "\033[36mSous-Chef Bot (&)\033[0m: [" + mao_b + "] (" + status_b + ")\n\n";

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

        frame += "\n[LOG DE EVENTOS DE SINCRONIZACAO (THREADS & SEMAFOROS)]\n";
        for (const auto& l : logs) {
            frame += "  " + l + "\n";
        }

        frame += "\nControles: [WASD] Mover | [E / Espaco] Interagir | [Q] Sair\n";

        std::cout << frame << std::flush;
        usleep(66000);
    }
}

void* GameEngine::entryFogao(void* arg)    { static_cast<GameEngine*>(arg)->loopFogao(); return nullptr; }
void* GameEngine::entryClientes(void* arg) { static_cast<GameEngine*>(arg)->loopClientes(); return nullptr; }
void* GameEngine::entrySousChef(void* arg) { static_cast<GameEngine*>(arg)->loopSousChef(); return nullptr; }
void* GameEngine::entryInput(void* arg)    { static_cast<GameEngine*>(arg)->loopInput(); return nullptr; }
void* GameEngine::entryRender(void* arg)   { static_cast<GameEngine*>(arg)->loopRender(); return nullptr; }

/**
 * [GERENCIAMENTO DE THREADS POSIX (pthread)]
 * Por que: O jogo exige tarefas autônomas simultâneas sem travar a interface
 * nem a entrada do teclado.
 * Como: Criamos 5 threads independentes via `pthread_create`:
 *  1. `t_fogao`: Temporizador assíncrono de cozimento (1s/tick).
 *  2. `t_clientes`: Gerador de pedidos e consumidor do balcão de entrega.
 *  3. `t_bot`: Sous-Chef autônomo que disputa o fogão e o balcão com o jogador.
 *  4. `t_input`: Leitura não-bloqueante do teclado (`termios`) e ações do jogador.
 *  5. `t_render`: Atualização contínua da interface ANSI e telemetria (~15 FPS).
 * Todas compartilham `GameEngine` protegido por `m_mutex_estado` e encerram
 * sincronamente via `pthread_join` quando `m_rodando` torna-se `false`.
 */
void GameEngine::iniciar() {
    TerminalGuard term_guard;

    pthread_t t_fogao, t_clientes, t_bot, t_input, t_render;

    // Instanciação das 5 threads concorrentes
    pthread_create(&t_fogao, nullptr, &GameEngine::entryFogao, this);
    pthread_create(&t_clientes, nullptr, &GameEngine::entryClientes, this);
    pthread_create(&t_bot, nullptr, &GameEngine::entrySousChef, this);
    pthread_create(&t_input, nullptr, &GameEngine::entryInput, this);
    pthread_create(&t_render, nullptr, &GameEngine::entryRender, this);

    // Aguarda o encerramento da thread de controle do jogador (tecla 'Q' ou tempo esgotado)
    pthread_join(t_input, nullptr);
    m_rodando = false;

    // Sincroniza o término limpo das demais threads antes de destruir os recursos
    pthread_join(t_fogao, nullptr);
    pthread_join(t_clientes, nullptr);
    pthread_join(t_bot, nullptr);
    pthread_join(t_render, nullptr);

    std::cout << "\033[H\033[2J=== FIM DE EXPEDIENTE NO OVERCOOKED-PTHREAD ===\n";
    std::cout << "Pontuacao Final: " << m_pontuacao
              << " | Pratos Entregues: " << m_pratos_entregues
              << " | Perdidos: " << m_pratos_perdidos << "\n";
}
