# 🍳 Overcooked-Pthread

> **Projeto Prático — SSC0140: Sistemas Operacionais I**  
> **Instituto de Ciências Matemáticas e de Computação (ICMC - USP)**  
> **Docente:** Profa. Dra. Kalinka Regina Lucas Jaquie Castelo Branco  

Um jogo cooperativo/competitivo de gerenciamento de cozinha em tempo real no terminal Linux, desenvolvido em **C++17** utilizando primitivas nativas **POSIX (`pthread` e `semaphore.h`)** para demonstrar na prática conceitos de concorrência, exclusão mútua, sincronização de processos leves e o problema clássico do **Produtor-Consumidor com Buffer Limitado**.

---

## 📋 Sumário

1. [Requisitos e Instalação](#-requisitos-e-instalação)
2. [Como Jogar](#-como-jogar)
3. [Arquitetura de Concorrência (Threads)](#-arquitetura-de-concorrência-threads)
4. [Sincronização e Semáforos POSIX](#-sincronização-e-semáforos-posix)
5. [Estrutura do Repositório](#-estrutura-do-repositório)

---

## 🛠️ Requisitos e Instalação

O projeto foi desenhado para não depender de bibliotecas gráficas externas de terceiros, utilizando apenas chamadas POSIX padrão do kernel Linux e *ANSI Escape Codes* via `termios`.

### Pré-requisitos
* Sistema Operacional **Linux** (ou WSL2 no Windows)
* Compilador **G++** com suporte a C++17 (`g++ >= 7.0`)
* Biblioteca **POSIX Threads (`libpthread`)** (nativa na `glibc`)
* Utilitário **`make`**

### Compilação e Execução

1. Clone o repositório e acesse a pasta raiz:
   ```bash
   git clone https://github.com/kaioken13/overcooked-pthread
   cd overcooked-pthread
   ```

2. Compile o projeto utilizando o `Makefile`:
   ```bash
   make
   ```

3. Execute o jogo no terminal (recomenda-se maximizar a janela do terminal para melhor visualização do painel de telemetria):
   ```bash
   ./overcooked-pthread
   ```

4. Para limpar os binários gerados:
   ```bash
   make clean
   ```

---

## 🎮 Como Jogar

Você controla o **Chef Principal (`@`)** em uma cozinha compartilhada com um **Sous-Chef Autônomo (`&`)** controlado por uma thread independente. O objetivo é preparar e entregar o maior número possível de pedidos dentro do expediente de **90 segundos** antes que a paciência dos clientes expire.

### Controles
| Tecla | Ação |
| :--- | :--- |
| **`W` `A` `S` `D`** | Movimenta o Chef (`@`) pelo grid da cozinha |
| **`E`** ou **`Espaço`** | Interage com a estação adjacente (pegar ingrediente, colocar/retirar do fogão, montar prato ou entregar) |
| **`Q`** | Encerra a partida imediatamente e finaliza todas as threads |

### Receitas e Fluxo de Preparo

1. **Hambúrguer (`+25 pts`):**
   * Vá até a **Geladeira (`x=1`, `y=1..2`)** e pressione `E` para pegar **`CARNE_CRUA`**.
   * Vá até o **Fogão (`y=1`)** e pressione `E` para ocupar uma das 2 bocas disponíveis.
   * Aguarde **5 segundos** até o status mudar para **`PRONTO!`** (atenção: se passar de **10 segundos**, a carne queima e vira **`QUEIMADO!`**).
   * Pressione `E` no fogão para retirar a **`CARNE_PRONTA`**.
   * Vá até a **Bancada de Montagem (`y=4`)** e pressione `E` para montar o **`HAMBURGUER`**.
   * Vá até o **Balcão de Entrega (`x=8`)** e pressione `E` para depositar o prato.

2. **Salada (`+25 pts`):**
   * Vá até o **Hortifruti (`x=1`, `y=3..4`)** e pressione `E` para pegar **`ALFACE`**.
   * Vá diretamente até a **Bancada de Montagem (`y=4`)** e pressione `E` para preparar a **`SALADA`** (não utiliza o fogão).
   * Entregue no **Balcão de Entrega (`x=8`)**.

---

## 🧵 Arquitetura de Concorrência (Threads)

O sistema instancia **5 threads POSIX (`pthread_t`)** que executam concorrentemente sobre um estado compartilhado (`GameState`), coordenando-se sem travar a interface do usuário:

| Thread | Função de Entrada | Responsabilidade no Sistema |
| :--- | :--- | :--- |
| **1. Thread Fogão** | `rotina_fogao` | Executa em background a cada 1s (`sleep(1)`), incrementando o tempo de cocção das bocas ativas e alterando o estado dos alimentos (`COZINHANDO` $\rightarrow$ `PRONTO` $\rightarrow$ `QUEIMADO`). |
| **2. Thread Clientes** | `rotina_clientes` | Controla o relógio da partida, gera novos pedidos periodicamente, decrementa o tempo de expiração dos tickets e atua como **Consumidor** retirando pratos prontos do balcão. |
| **3. Thread Sous-Chef (Bot)** | `rotina_sous_chef` | Agente autônomo (`&`) que navega pelo mapa e disputa **concorrentemente** com o jogador humano as mesmas bocas do fogão e vagas no balcão de entrega, demonstrando bloqueio real em semáforos. |
| **4. Thread Input** | `rotina_input` | Lê entradas do teclado em modo não-bloqueante (`termios` raw mode) e executa as ações de movimentação e interação do jogador (`@`). |
| **5. Thread Render** | `rotina_render` | Atualiza a interface ASCII e o painel de telemetria dos semáforos (`sem_getvalue`) a ~15 FPS, lendo o estado global de forma segura. |

### Encerramento Limpo (Graceful Shutdown)
Quando o tempo expira ou o jogador pressiona `Q`, a flag atômica `std::atomic<bool> rodando` é alterada para `false` e a thread principal (`main`) aguarda a finalização segura de todas as threads trabalhadoras via `pthread_join()`, garantindo que todos os destrutores RAII destruam os semáforos e mutexes sem vazamento de recursos.

---

## 🔒 Sincronização e Semáforos POSIX

Para evitar **condições de corrida (*race conditions*)**, **inconsistência de memória** e ***deadlocks***, todas as primitivas de `semaphore.h` e `pthread.h` foram encapsuladas sob o padrão **RAII** em `src/SyncPrimitives.hpp`.

### 1. Semáforo Contador para Recursos Finitos (`CookingStation`)
* **Primitiva:** `sem_t m_sem_bocas` inicializado com `valor = 2` (`NUM_BOCAS_FOGAO`).
* **Por que foi utilizado:** O fogão possui apenas 2 bocas físicas. Tanto o **Jogador** quanto o **Sous-Chef Bot** tentam cozinhar simultaneamente.
* **Como funciona:**
  * Ao iniciar um cozimento (`iniciarCozimento()`), a thread executa `sem_wait(&m_sem_bocas)` (operação *down* / $P$). Se ambas as bocas estiverem ocupadas (`valor == 0`), a thread é suspensa pelo escalonador do SO (visível na tela como `AGUARDANDO_SEM_FOGAO`).
  * Ao retirar um alimento pronto ou queimado (`retirarDoFogao()`), a thread executa `sem_post(&m_sem_bocas)` (operação *up* / $V$), incrementando o contador e acordando imediatamente uma thread que estivesse bloqueada na fila do semáforo.

### 2. Problema do Produtor-Consumidor (`DeliveryCounter`)
* **Primitivas:**
  * `sem_t m_sem_vazios`: Semáforo contador inicializado com `CAPACIDADE_BALCAO = 3` (controla espaços livres no buffer).
  * `sem_t m_sem_cheios`: Semáforo contador inicializado com `0` (controla pratos prontos aguardando retirada).
  * `pthread_mutex_t m_mutex`: Garante exclusão mútua na manipulação dos índices (`m_inicio`, `m_fim`) do buffer circular.
* **Por que foi utilizado:** Desacopla a velocidade de produção dos chefs (Jogador e Bot) da taxa de consumo dos clientes em um balcão de capacidade limitada.
* **Como funciona:**
  * **Produtores (`depositarPrato`):** Executam `sem_wait(&m_sem_vazios)` para garantir que há espaço no balcão, adquirem `m_mutex` para inserir o prato no array circular e sinalizam `sem_post(&m_sem_cheios)`.
  * **Consumidor (`retirarPrato`):** A `thread_clientes` executa `sem_wait(&m_sem_cheios)`, adquire `m_mutex` para remover o prato mais antigo e sinaliza `sem_post(&m_sem_vazios)` liberando espaço.

### 3. Exclusão Mútua do Estado Global e Prevenção de Deadlock
* **Primitiva:** `pthread_mutex_t mutex_estado` (gerenciado via `ScopedLock`).
* **Prevenção de Deadlock:** Nenhuma thread bloqueia em um semáforo (`sem_wait`) enquanto mantém `mutex_estado` travado. Os bloqueios de mutex são estritamente locais e de curta duração (apenas leitura/escrita de coordenadas, inventário e logs), eliminando a condição de *Hold and Wait* (posse e espera) e prevenindo impasses entre as threads.

---

## 📁 Estrutura do Repositório

```text
overcooked-pthread/
├── Makefile                  # Script de compilação com flags -std=c++17 e -pthread
├── README.md                 # Manual do usuário e documentação técnica de SO
└── src/
    ├── SyncPrimitives.hpp    # Wrappers RAII para sem_t e pthread_mutex_t
    ├── KitchenStation.hpp    # Lógica do fogão e semáforo contador de recursos finitos
    ├── OrderQueue.hpp        # Implementação do buffer circular Produtor-Consumidor
    └── main.cpp              # Inicialização das 5 pthreads, lógica de jogo e renderização
```
