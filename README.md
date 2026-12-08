# 🍳 Overcooked-Pthread

> **Projeto Prático — SSC0140: Sistemas Operacionais I**  
> **Instituto de Ciências Matemáticas e de Computação (ICMC - USP — São Carlos)**  
> **Docente:** Profa. Dra. Kalinka Regina Lucas Jaquie Castelo Branco

Jogo concorrente de gerenciamento de cozinha em tempo real no terminal Linux, desenvolvido em **C++17** utilizando **Threads POSIX (`pthread`)** e **Semáforos POSIX (`semaphore.h`)** para demonstrar na prática problemas clássicos de sincronização de sistemas operacionais — **Alocação de Recursos Finitos** e **Produtor-Consumidor com Buffer Limitado** — com telemetria nativa (`sem_getvalue`) e log de eventos exibidos ao vivo na interface.

---

## 📋 Sumário

1. [Requisitos e Instalação](#-requisitos-e-instalação)
2. [Manual do Jogador](#-manual-do-jogador)
3. [Arquitetura Modular do Projeto](#-arquitetura-modular-do-projeto)
4. [Documentação Técnica: Threads e Semáforos](#-documentação-técnica-threads-e-semáforos)
   - [4.1. Gerenciamento de Threads POSIX](#41-gerenciamento-de-threads-posix-srcgameenginehpp-e-srcgameenginecpp)
   - [4.2. Semáforos POSIX](#42-semáforos-posix-srcsyncprimitiveshpp-srckitchenstationcpp-e-srcorderqueuecpp)
   - [4.3. Exclusão Mútua e Prevenção de Deadlock](#43-exclusão-mútua-e-prevenção-de-deadlock)

---

## 🛠️ Requisitos e Instalação

O projeto não depende de bibliotecas gráficas externas de terceiros: a renderização utiliza **ANSI Escape Codes** e a leitura de teclado não-bloqueante utiliza **`termios`** nativo do Linux.

### Pré-requisitos
* Sistema Operacional **Linux** (ou WSL2 no Windows)
* Compilador **`g++`** com suporte a C++17 e biblioteca `pthread` (`build-essential`)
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
3. Execute o jogo no terminal (recomenda-se maximizar a janela para visualizar todo o painel de telemetria):
   ```bash
   ./overcooked-pthread
   ```
4. Para limpar os arquivos objeto (`build/`) e o executável gerado:
   ```bash
   make clean
   ```

---

## 🎮 Manual do Jogador

### Objetivo
Atender o maior número possível de pedidos dos clientes dentro do expediente de **90 segundos** (`DURACAO_PARTIDA_SEG`), cooperando e disputando estações de trabalho com um **Sous-Chef Bot (`&`)** autônomo executado em uma thread independente.

### Controles

| Tecla | Ação |
| :--- | :--- |
| **`W` `A` `S` `D`** | Movimenta o Chef Jogador (`@`) pela grade da cozinha (`8x4`) |
| **`E`** ou **`Espaço`** | Interage com a estação adjacente (pegar ingrediente, colocar/retirar do fogão, montar prato ou entregar no balcão) |
| **`Q`** | Encerra a partida antecipadamente e sincroniza o término limpo das threads |

### Fluxo das Receitas e Estações

| Receita | Passo 1 (Coleta) | Passo 2 (Preparo) | Passo 3 (Montagem) | Passo 4 (Entrega) |
| :--- | :--- | :--- | :--- | :--- |
| **Hambúrguer** (`+25 pts`) | **Geladeira** (`x=1, y=1..2`): pega `CARNE_CRUA` | **Fogão** (`y=1`): cozinha por **5s** (`PRONTO`) — queima após **10s** (`QUEIMADO`) | **Bancada** (`y=4`): transforma `CARNE_PRONTA` em `HAMBURGUER` | **Balcão** (`x=8`): deposita o prato |
| **Salada** (`+25 pts`) | **Hortifruti** (`x=1, y=3..4`): pega `ALFACE` | *Não utiliza fogão* | **Bancada** (`y=4`): transforma `ALFACE` em `SALADA` | **Balcão** (`x=8`): deposita o prato |

---

## 📁 Arquitetura Modular do Projeto

```text
overcooked-pthread/
├── Makefile                  # Compilação modular em build/*.o com -std=c++17 e -pthread
├── README.md                 # Manual do usuário e documentação técnica de SO
└── src/
    ├── SyncPrimitives.hpp    # Wrappers RAII para sem_t e pthread_mutex_t
    ├── KitchenStation.hpp    # Declaração da estação de fogão (recurso contado)
    ├── KitchenStation.cpp    # Implementação do semáforo contador m_sem_bocas
    ├── OrderQueue.hpp        # Declaração do balcão de entrega (Produtor-Consumidor)
    ├── OrderQueue.cpp        # Implementação do buffer circular com m_sem_vazios e m_sem_cheios
    ├── GameEngine.hpp        # Declaração do motor do jogo e assinaturas das threads
    ├── GameEngine.cpp        # Criação (pthread_create), loops concorrentes e pthread_join
    └── main.cpp              # Ponto de entrada que instancia e inicia GameEngine
```

---

## 🔒 Documentação Técnica: Threads e Semáforos

### 4.1. Gerenciamento de Threads POSIX (`src/GameEngine.hpp` e `src/GameEngine.cpp`)

Em `GameEngine::iniciar()`, o processo principal instancia **5 threads POSIX concorrentes** via `pthread_create`, passando `this` como contexto compartilhado através de funções adaptadoras estáticas (`entryFogao`, `entryClientes`, `entrySousChef`, `entryInput`, `entryRender`):

| Identificador | Método Executado | Papel no Sistema |
| :--- | :--- | :--- |
| `t_fogao` | `GameEngine::loopFogao()` | Avança a cada 1 segundo (`sleep(1)`) o tempo de cocção das bocas ocupadas via `CookingStation::tickCozimento()`, atualizando estados de `COZINHANDO` $\rightarrow$ `PRONTO` $\rightarrow$ `QUEIMADO`. |
| `t_clientes` | `GameEngine::loopClientes()` | Decrementa o cronômetro da partida, cria novos pedidos a cada 7s, verifica expirações e atua como **Consumidor** retirando pratos prontos do balcão. |
| `t_bot` | `GameEngine::loopSousChef()` | Controla o Sous-Chef autônomo (`&`), que coleta carne, disputa vagas no fogão e deposita hambúrgueres prontos no balcão como **Produtor**. |
| `t_input` | `GameEngine::loopInput()` | Lê teclas em modo não-bloqueante (`termios`) e executa movimentação e interações do Chef Jogador (`@`). |
| `t_render` | `GameEngine::loopRender()` | Atualiza o frame no terminal (~15 FPS), consultando o estado das estações e os valores instantâneos dos semáforos (`sem_getvalue`). |

**Encerramento Limpo (*Graceful Shutdown*):** Quando o jogador pressiona `Q` ou `m_tempo_restante` chega a zero, a flag atômica `std::atomic<bool> m_rodando` é definida como `false` e `GameEngine::iniciar()` aguarda todas as threads trabalhadoras via `pthread_join()` antes de destruir os descritores de sincronização.

---

### 4.2. Semáforos POSIX (`src/SyncPrimitives.hpp`, `src/KitchenStation.cpp` e `src/OrderQueue.cpp`)

A classe `PosixSemaphore` (`SyncPrimitives.hpp`) encapsula `sem_t` da biblioteca `<semaphore.h>` com inicialização `sem_init(&sem, 0, valor_inicial)` (`pshared = 0` para compartilhamento entre threads do mesmo processo) e destruição automática via `sem_destroy(&sem)`.

#### A. Controle de Recursos Finitos — Fogão (`CookingStation`)
* **Onde:** `CookingStation::iniciarCozimento()` e `CookingStation::retirarDoFogao()` em `src/KitchenStation.cpp`.
* **Por que:** O fogão possui apenas **2 bocas** (`NUM_BOCAS_FOGAO = 2`) disputadas simultaneamente pelas threads `t_input` (Jogador) e `t_bot` (Sous-Chef).
* **Como funciona:**
  1. `m_sem_bocas` é inicializado com `2`.
  2. Quando uma thread tenta colocar carne no fogão, chama `m_sem_bocas.wait()` (`sem_wait`). Se ambas as bocas estiverem ocupadas (`sem == 0`), a thread do Sous-Chef é suspensa pelo escalonador do SO (`AGUARDANDO_SEM_FOGAO`) até que uma vaga seja liberada.
  3. Ao retirar um alimento pronto ou queimado, `retirarDoFogao()` libera o slot sob `m_mutex` e executa `m_sem_bocas.post()` (`sem_post`), acordando a thread bloqueada.

#### B. Problema Produtor-Consumidor — Balcão de Entrega (`DeliveryCounter`)
* **Onde:** `DeliveryCounter::depositarPrato()` e `DeliveryCounter::retirarPrato()` em `src/OrderQueue.cpp`.
* **Por que:** Sincronizar a entrega de pratos montados pelos chefs (**Produtores**: `t_input` e `t_bot`) com a retirada pelos clientes (**Consumidor**: `t_clientes`) em um balcão de buffer circular com capacidade máxima de **3 pratos** (`CAPACIDADE_BALCAO = 3`).
* **Como funciona:**
  1. `m_sem_vazios` inicia com `3` (vagas disponíveis no balcão) e `m_sem_cheios` inicia com `0` (pratos prontos aguardando retirada).
  2. **Produtor (`depositarPrato`):** Executa `m_sem_vazios.wait()`, insere o `ItemPedido` no buffer circular (`m_buffer[m_fim]`) protegido por `m_mutex` e sinaliza `m_sem_cheios.post()`.
  3. **Consumidor (`retirarPrato`):** Executa `m_sem_cheios.wait()`, remove o item mais antigo (`m_buffer[m_inicio]`) sob `m_mutex` e libera a vaga com `m_sem_vazios.post()`.

---

### 4.3. Exclusão Mútua e Prevenção de Deadlock

* **Seções Críticas:** A classe `PosixMutex` (`pthread_mutex_t`) combinada com `ScopedLock` (RAII) protege todas as leituras e escritas em `m_mutex_estado` (coordenadas, inventários, fila de pedidos e logs) e nos buffers internos (`m_bocas` e `m_buffer`).
* **Prevenção de Deadlock:**
  1. Nenhuma thread retém um mutex enquanto executa operações bloqueantes de semáforo (`sem_wait` ocorre sempre **fora** do escopo de `ScopedLock`).
  2. Os mutexes internos de `CookingStation` e `DeliveryCounter` são encapsulados e nunca são adquiridos de forma aninhada com `m_mutex_estado`, eliminando espera circular.
