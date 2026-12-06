/* =====================================================================
 * REV.IA - DECIFRA.IA | Modo terminal
 * Projeto Integrador 2 - PIF (Unidade 2)
 *
 * Versão de terminal do jogo: sem janela, só printf/fgets.
 * Reaproveita os DADOS e as REGRAS do jogo (chamados, perguntas, finais),
 * que ficam em tabelas de structs em src/narrative e src/education, e
 * não dependem da Raylib.
 *
 * Missões jogáveis do início ao fim:
 *   1) Jornada completa  - 4 atos, 7 chamados, 4 avaliações, mini-jogo de viés e final
 *   2) Rotina de chamados - escolha um chamado de cidadão e decida
 *   3) Avaliação conceitual - 5 perguntas de uma das 4 sessões
 *
 * Capítulos usados: if/else, switch-case, operador ternário, funções com
 * protótipos, recursão, vetores, matrizes, strings (string.h), struct,
 * typedef e enum.
 * ===================================================================== */

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "core/config.h"
#include "education/quiz.h"
#include "narrative/decisions.h"
#include "narrative/missions.h"
#include "systems/progression.h"

#ifdef _WIN32
#include <windows.h>
#endif

/* ---------------------------------------------------------------------
 * Constantes
 * ------------------------------------------------------------------- */
#define TAM_ENTRADA      64   /* tamanho do buffer de leitura de teclado */
#define TAM_NOME         24   /* nome do jogador, com o '\0' */
#define NUM_BAIRROS       3   /* linhas da matriz do mini-jogo de viés */
#define LARGURA_BARRA    20   /* largura da barra de Confiança Pública */
#define ENTRADA_ENCERRADA (-1) /* devolvido quando o teclado fecha (Ctrl+D / Ctrl+Z) */
#define MARGEM_VIES_OK    5   /* diferença máxima (em pontos) entre bairros para considerar justo */

/* ---------------------------------------------------------------------
 * Tipos
 * ------------------------------------------------------------------- */

/* Estado do jogo: controla qual tela está ativa no laço da main. */
typedef enum {
    ESTADO_MENU,
    ESTADO_JOGANDO,
    ESTADO_FIM_DE_JOGO,
    ESTADO_SAIR
} EstadoJogo;

/* Opções do menu principal (usadas no switch-case). */
typedef enum {
    OPCAO_SAIR = 0,
    OPCAO_JORNADA,
    OPCAO_CHAMADOS,
    OPCAO_AVALIACAO,
    OPCAO_DIFICULDADE,
    OPCAO_STATUS,
    OPCAO_ULTIMA = OPCAO_STATUS
} OpcaoMenu;

/* Resposta a uma pergunta de sim ou não. */
typedef enum {
    RESPOSTA_ENCERRADA = -1,
    RESPOSTA_NAO = 0,
    RESPOSTA_SIM = 1
} RespostaSimNao;

/* Dados do jogador. O campo "progresso" reaproveita a struct do jogo. */
typedef struct {
    char     nome[TAM_NOME];
    Progress progresso;      /* confiança, chamados e avaliações concluídos, dificuldade */
    int      acertosTotais;  /* respostas certas nas avaliações */
    int      errosTotais;    /* respostas erradas nas avaliações */
} Jogador;

/* Um bairro do mini-jogo de viés: aprovação de crédito (em %) antes e depois de corrigir. */
typedef struct {
    const char *nome;
    int taxaHistorica;    /* aprovação com os dados enviesados */
    int taxaEquilibrada;  /* aprovação com os rótulos históricos corrigidos */
} Bairro;

/* ---------------------------------------------------------------------
 * Dados do jogo (tabelas, não lógica)
 * ------------------------------------------------------------------- */

/* Abertura de cada ato. */
static const char *INTRODUCAO_ATO[NUM_ACTS] = {
    "Seu primeiro dia no Departamento de Alfabetização Algorítmica. Antes de atender cidadãos, mostre que entende o básico de IA.",
    "A NÓVA decide trânsito, crédito, notícias e saúde. Quatro cidadãos abriram chamados e esperam uma resposta sua.",
    "Estoura o escândalo do Arquivo Sul: dados que punem um bairro inteiro. Investigue o conjunto de treino e decida o que corrigir.",
    "A cidade espera uma posição pública. Duas decisões finais, uma última avaliação e o futuro da NÓVA."
};

/* Bairros do mini-jogo de viés. */
static const Bairro BAIRROS[NUM_BAIRROS] = {
    { "Centro",     82, 80 },
    { "Zona Norte", 78, 79 },
    { "Bairro Sul", 41, 78 }
};

/* ---------------------------------------------------------------------
 * Protótipos (todas as funções são declaradas antes da main)
 * ------------------------------------------------------------------- */

/* Entrada de dados com validação */
static bool           lerLinha(char *destino, size_t tamanho);
static int            lerOpcaoNumerica(const char *convite, int minimo, int maximo);
static RespostaSimNao perguntarSimNao(const char *convite);
static bool           esperarEnter(void);
static void           lerNomeJogador(char *nome, size_t tamanho);
static void           aparar(char *texto);

/* Apresentação */
static void exibirTitulo(void);
static void exibirMenu(void);
static void exibirStatus(const Jogador *jogador);
static void exibirBarraConfianca(int confianca);
static void exibirFinal(const Jogador *jogador);
static void exibirResumoAto(const Jogador *jogador, int ato);

/* Lógica do jogo */
static void inicializarJogador(Jogador *jogador);
static void reiniciarCampanha(Jogador *jogador);
static void escolherDificuldade(Jogador *jogador);
static bool executarChamado(Jogador *jogador, int idChamado);
static bool executarRotinaDeChamados(Jogador *jogador);
static bool executarAvaliacao(Jogador *jogador, int sessao);
static bool escolherEExecutarAvaliacao(Jogador *jogador);
static bool executarMinijogoVies(Jogador *jogador);
static bool executarJornada(Jogador *jogador);
static int  calcularDisparidade(int taxas[][2], int coluna);
static int  somarImpactoDecisoes(const Progress *progresso, int indice);

/* Controle de fluxo */
static EstadoJogo tratarMenu(Jogador *jogador);
static EstadoJogo tratarFimDeJogo(void);
static void       configurarConsole(void);

/* Indica que o teclado foi fechado (EOF): o jogo encerra sem travar. */
static bool entradaEncerrada = false;

/* ---------------------------------------------------------------------
 * main: laço principal controlado por um enum de estados
 * ------------------------------------------------------------------- */
int main(void)
{
    Jogador    jogador;
    EstadoJogo estado = ESTADO_MENU;

    configurarConsole();
    inicializarJogador(&jogador);
    exibirTitulo();
    lerNomeJogador(jogador.nome, sizeof jogador.nome);
    printf("\nBem-vindo(a), %s! Sua missão: auditar a NÓVA e recuperar a Confiança Pública.\n", jogador.nome);

    while (estado != ESTADO_SAIR) {
        switch (estado) {
        case ESTADO_MENU:
            estado = tratarMenu(&jogador);
            break;
        case ESTADO_JOGANDO:
            /* Jornada completa: se o teclado fechar no meio, encerra com educação. */
            estado = executarJornada(&jogador) ? ESTADO_FIM_DE_JOGO : ESTADO_SAIR;
            break;
        case ESTADO_FIM_DE_JOGO:
            estado = tratarFimDeJogo();
            break;
        case ESTADO_SAIR:
        default:
            estado = ESTADO_SAIR;
            break;
        }
    }

    printf("\nObrigado por jogar, %s! Continue perguntando como a IA decide.\n", jogador.nome);
    return 0;
}

/* =====================================================================
 * ENTRADA DE DADOS
 * ===================================================================== */

/* Remove espaços do começo e do fim do texto (edita o próprio vetor). */
static void aparar(char *texto)
{
    size_t tamanho = strlen(texto);
    size_t inicio = 0;

    while (tamanho > 0 && isspace((unsigned char)texto[tamanho - 1])) {
        texto[--tamanho] = '\0';
    }
    while (texto[inicio] != '\0' && isspace((unsigned char)texto[inicio])) {
        inicio++;
    }
    if (inicio > 0) {
        memmove(texto, texto + inicio, tamanho - inicio + 1);
    }
}

/* Lê uma linha do teclado com controle de limite.
 * - Linhas maiores que o buffer são descartadas por inteiro e devolvidas vazias
 *   (a validação de quem chamou então pede de novo).
 * - Devolve false quando o teclado foi fechado (EOF). */
static bool lerLinha(char *destino, size_t tamanho)
{
    if (fgets(destino, (int)tamanho, stdin) == NULL) {
        destino[0] = '\0';
        entradaEncerrada = true;
        return false;
    }

    size_t posicaoQuebra = strcspn(destino, "\n");
    if (destino[posicaoQuebra] == '\n') {
        destino[posicaoQuebra] = '\0';
    } else {
        /* a linha não coube no buffer: joga fora o resto e invalida */
        int caractere;
        while ((caractere = getchar()) != '\n' && caractere != EOF) {
            /* descarta */
        }
        destino[0] = '\0';
    }
    aparar(destino);
    return true;
}

/* Pede um número inteiro entre minimo e maximo e repete até ser válido.
 * Aceita só dígitos (com sinal opcional): "abc", "3x", "" e números fora da faixa são recusados. */
static int lerOpcaoNumerica(const char *convite, int minimo, int maximo)
{
    char entrada[TAM_ENTRADA];

    while (true) {
        printf("%s", convite);
        fflush(stdout);
        if (!lerLinha(entrada, sizeof entrada)) {
            return ENTRADA_ENCERRADA;
        }

        char *fimDoNumero = NULL;
        errno = 0;
        long valor = strtol(entrada, &fimDoNumero, 10);
        bool valida = entrada[0] != '\0' && *fimDoNumero == '\0' && errno == 0
                      && valor >= minimo && valor <= maximo;

        if (valida) {
            return (int)valor;
        }
        printf("  Entrada inválida. Digite um número de %d a %d.\n", minimo, maximo);
    }
}

/* Pergunta S/N. Aceita "s", "sim", "n", "nao", "não" em qualquer caixa. */
static RespostaSimNao perguntarSimNao(const char *convite)
{
    char entrada[TAM_ENTRADA];
    char maiusculo[TAM_ENTRADA];

    while (true) {
        printf("%s", convite);
        fflush(stdout);
        if (!lerLinha(entrada, sizeof entrada)) {
            return RESPOSTA_ENCERRADA;
        }

        size_t tamanho = strlen(entrada);
        for (size_t i = 0; i <= tamanho; i++) {
            maiusculo[i] = (char)toupper((unsigned char)entrada[i]);
        }

        if (strcmp(maiusculo, "S") == 0 || strcmp(maiusculo, "SIM") == 0) {
            return RESPOSTA_SIM;
        }
        if (strcmp(maiusculo, "N") == 0 || strcmp(maiusculo, "NAO") == 0
            || strcmp(entrada, "não") == 0 || strcmp(entrada, "Não") == 0) {
            return RESPOSTA_NAO;
        }
        printf("  Entrada inválida. Responda com S (sim) ou N (não).\n");
    }
}

/* Espera o jogador apertar ENTER. Devolve false se o teclado fechou. */
static bool esperarEnter(void)
{
    char entrada[TAM_ENTRADA];

    printf("\n[ENTER para continuar] ");
    fflush(stdout);
    return lerLinha(entrada, sizeof entrada);
}

/* Lê o nome do jogador: de 1 a TAM_NOME-1 caracteres. */
static void lerNomeJogador(char *nome, size_t tamanho)
{
    char entrada[TAM_ENTRADA];

    while (true) {
        printf("Como devemos chamar você, Decifrador(a)? ");
        fflush(stdout);
        if (!lerLinha(entrada, sizeof entrada)) {
            strncpy(nome, "Decifrador", tamanho - 1);
            nome[tamanho - 1] = '\0';
            return;
        }
        if (strlen(entrada) == 0) {
            printf("  O nome não pode ficar vazio.\n");
        } else if (strlen(entrada) >= tamanho) {
            printf("  Nome muito longo (máximo %zu caracteres).\n", tamanho - 1);
        } else {
            strncpy(nome, entrada, tamanho - 1);
            nome[tamanho - 1] = '\0';
            return;
        }
    }
}

/* =====================================================================
 * APRESENTAÇÃO
 * ===================================================================== */

static void exibirTitulo(void)
{
    printf("\n============================================================\n");
    printf("   REV.IA - DECIFRA.IA  |  modo terminal  |  versão 3.0\n");
    printf("   Alfabetização em Inteligência Artificial\n");
    printf("============================================================\n\n");
}

static void exibirMenu(void)
{
    printf("\n------------------------ MENU PRINCIPAL ----------------------\n");
    printf("  1) Jornada completa (4 atos, 7 chamados, 4 avaliações e final)\n");
    printf("  2) Missão: rotina de chamados\n");
    printf("  3) Missão: avaliação conceitual\n");
    printf("  4) Dificuldade\n");
    printf("  5) Meu progresso\n");
    printf("  0) Sair\n");
    printf("--------------------------------------------------------------\n");
}

/* Desenha a barra de Confiança Pública, por exemplo [##########----------] 50/100. */
static void exibirBarraConfianca(int confianca)
{
    int cheios = confianca * LARGURA_BARRA / 100;

    printf("[");
    for (int i = 0; i < LARGURA_BARRA; i++) {
        putchar(i < cheios ? '#' : '-');
    }
    printf("] %d/100\n", confianca);
}

static void exibirStatus(const Jogador *jogador)
{
    const Progress *progresso = &jogador->progresso;
    int avaliacoesConcluidas = 0;

    for (int sessao = 0; sessao < NUM_QUIZ_SESSIONS; sessao++) {
        if ((progresso->quiz_done >> sessao) & 1u) {
            avaliacoesConcluidas++;
        }
    }

    printf("\n--- Progresso de %s ---\n", jogador->nome);
    printf("Dificuldade: %s\n", config_difficulty_name((Difficulty)progresso->difficulty));
    printf("Confiança Pública: ");
    exibirBarraConfianca(progresso->trust);
    printf("Chamados concluídos: %d de %d\n", progress_calls_done_count(progresso), NUM_CALLS);
    printf("Avaliações concluídas: %d de %d\n", avaliacoesConcluidas, NUM_QUIZ_SESSIONS);
    printf("Respostas certas: %d | erradas: %d\n", jogador->acertosTotais, jogador->errosTotais);
}

static void exibirResumoAto(const Jogador *jogador, int ato)
{
    printf("\n>>> %s concluído. Confiança Pública: ", act_title(ato));
    exibirBarraConfianca(jogador->progresso.trust);
}

/* Mostra o final alcançado e o balanço da campanha. */
static void exibirFinal(const Jogador *jogador)
{
    const EndingInfo *final = ending_info(jogador->progresso.ending);

    printf("\n============================================================\n");
    printf("   FINAL: %s\n", final->title);
    printf("============================================================\n");
    for (int i = 0; i < 3; i++) {
        printf("%s\n\n", final->lines[i]);
    }
    printf("   *** %s ***\n\n", final->punch);

    printf("Balanço de %s:\n", jogador->nome);
    printf("  Confiança Pública final: ");
    exibirBarraConfianca(jogador->progresso.trust);
    printf("  Decisões ideais nos chamados: %d de %d\n",
           decisions_good_count(&jogador->progresso), NUM_CALLS);
    printf("  Impacto total das decisões nos chamados: %+d\n",
           somarImpactoDecisoes(&jogador->progresso, 0));
    printf("  Avaliações: %d %s e %d %s\n",
           jogador->acertosTotais, jogador->acertosTotais == 1 ? "acerto" : "acertos",
           jogador->errosTotais, jogador->errosTotais == 1 ? "erro" : "erros");
}

/* =====================================================================
 * LÓGICA DO JOGO
 * ===================================================================== */

static void inicializarJogador(Jogador *jogador)
{
    memset(jogador, 0, sizeof *jogador);
    progress_init(&jogador->progresso);
}

/* Zera a campanha mas mantém nome e dificuldade escolhida. */
static void reiniciarCampanha(Jogador *jogador)
{
    int dificuldade = jogador->progresso.difficulty;

    progress_init(&jogador->progresso);
    jogador->progresso.difficulty = dificuldade;
    jogador->acertosTotais = 0;
    jogador->errosTotais = 0;
}

static void escolherDificuldade(Jogador *jogador)
{
    printf("\nDificuldade (muda o sorteio das perguntas):\n");
    for (int nivel = 0; nivel < DIFF_COUNT; nivel++) {
        printf("  %d) %s\n", nivel + 1, config_difficulty_name((Difficulty)nivel));
    }

    int escolha = lerOpcaoNumerica("Escolha (1-3): ", 1, DIFF_COUNT);
    if (escolha != ENTRADA_ENCERRADA) {
        jogador->progresso.difficulty = escolha - 1;
        printf("Dificuldade definida: %s.\n",
               config_difficulty_name((Difficulty)jogador->progresso.difficulty));
    }
}

/* Soma, de forma recursiva, o impacto das decisões já tomadas nos chamados.
 * Caso base: passou do último chamado. Passo: soma o chamado atual e chama para o próximo. */
static int somarImpactoDecisoes(const Progress *progresso, int indice)
{
    if (indice >= NUM_CALLS) {
        return 0;
    }

    int escolha = progresso->call_choice[indice];
    const Call *chamado = call_get(indice);
    int impactoAtual = (escolha >= 0 && chamado != NULL) ? chamado->opts[escolha].trust : 0;

    return impactoAtual + somarImpactoDecisoes(progresso, indice + 1);
}

/* Joga UM chamado: mostra o caso, valida a escolha e aplica o impacto.
 * Devolve false só se o teclado fechou. */
static bool executarChamado(Jogador *jogador, int idChamado)
{
    const Call *chamado = call_get(idChamado);
    if (chamado == NULL) {
        return true;
    }

    bool jaConcluido = (jogador->progresso.calls_done >> idChamado) & 1u;

    printf("\n============================================================\n");
    printf(" CHAMADO [%s]: %s\n", chamado->region, chamado->title);
    printf("============================================================\n");
    printf("%s\n\n%s\n\n", chamado->context, chamado->problem);

    for (int i = 0; i < chamado->nopts; i++) {
        printf("  %d) %s\n", i + 1, chamado->opts[i].label);
    }

    int escolha = lerOpcaoNumerica("\nSua decisão: ", 1, chamado->nopts);
    if (escolha == ENTRADA_ENCERRADA) {
        return false;
    }

    int impacto = call_apply(&jogador->progresso, idChamado, escolha - 1);
    int melhor = call_best_option(chamado);

    printf("\nConsequência: %s\n", chamado->opts[escolha - 1].consequence);
    if (escolha - 1 == melhor) {
        printf("Melhor decisão possível!\n");
    } else {
        printf("A melhor alternativa era a %d) %s\n", melhor + 1, chamado->opts[melhor].label);
    }
    printf("Para aprender: %s\n", chamado->explanation);

    if (jaConcluido) {
        printf("(Chamado já concluído antes: a Confiança Pública não muda.)\n");
    } else {
        printf("Confiança Pública %+d -> ", impacto);
        exibirBarraConfianca(jogador->progresso.trust);
    }
    return true;
}

/* Missão avulsa: o jogador escolhe qual chamado atender. */
static bool executarRotinaDeChamados(Jogador *jogador)
{
    printf("\nChamados abertos na cidade:\n");
    for (int id = 0; id < NUM_CALLS; id++) {
        const Call *chamado = call_get(id);
        bool concluido = (jogador->progresso.calls_done >> id) & 1u;
        printf("  %d) [%s] %s%s\n", id + 1, chamado->region, chamado->title,
               concluido ? "  (concluído)" : "");
    }

    int escolha = lerOpcaoNumerica("Qual chamado atender? (1-7): ", 1, NUM_CALLS);
    if (escolha == ENTRADA_ENCERRADA) {
        return false;
    }
    return executarChamado(jogador, escolha - 1);
}

/* Joga UMA avaliação (sessão) de QUIZ_LEN perguntas.
 * Cada acerto vale +2 e cada erro -3 na Confiança Pública; errar não reinicia.
 * A soma só é aplicada na primeira conclusão da sessão. */
static bool executarAvaliacao(Jogador *jogador, int sessao)
{
    QuizRun rodada;
    uint32_t semente = (uint32_t)time(NULL) + 7919u * (uint32_t)(sessao + 1);

    quiz_start_diff(&rodada, sessao, semente, jogador->progresso.difficulty);

    printf("\n============================================================\n");
    printf(" %s\n", quiz_session_title(sessao));
    printf(" %d perguntas | acerto +%d | erro -%d\n", QUIZ_LEN, QUIZ_TRUST_RIGHT, QUIZ_TRUST_WRONG);
    printf("============================================================\n");

    while (!rodada.finished) {
        const QuizQuestion *pergunta = quiz_current(&rodada);

        printf("\nPergunta %d de %d\n%s\n", rodada.cur + 1, QUIZ_LEN, pergunta->question);
        for (int i = 0; i < 4; i++) {
            printf("  %d) %s\n", i + 1, quiz_option_text(&rodada, i));
        }

        int escolha = lerOpcaoNumerica("Sua resposta (1-4): ", 1, 4);
        if (escolha == ENTRADA_ENCERRADA) {
            return false;
        }

        bool acertou = quiz_answer(&rodada, escolha - 1);
        printf("%s\n", acertou ? "Correto!" : "Errado.");
        if (!acertou) {
            int certa = quiz_correct_display_index(&rodada);
            printf("A resposta certa era a %d) %s\n", certa + 1, quiz_option_text(&rodada, certa));
        }
        printf("Por quê: %s\n", pergunta->explanation);

        quiz_next(&rodada);
        if (!rodada.finished && !esperarEnter()) {
            return false;
        }
    }

    int soma = quiz_trust_delta(&rodada);
    bool primeiraVez = !((jogador->progresso.quiz_done >> sessao) & 1u);

    jogador->acertosTotais += rodada.correct_count;
    jogador->errosTotais += rodada.wrong_count;

    printf("\nResultado: %d %s e %d %s (soma %+d).\n",
           rodada.correct_count, rodada.correct_count == 1 ? "acerto" : "acertos",
           rodada.wrong_count, rodada.wrong_count == 1 ? "erro" : "erros", soma);
    if (primeiraVez) {
        progress_add_trust(&jogador->progresso, soma);
        jogador->progresso.quiz_done |= 1u << sessao;
        printf("Confiança Pública -> ");
        exibirBarraConfianca(jogador->progresso.trust);
    } else {
        printf("(Avaliação já concluída antes: a Confiança Pública não muda.)\n");
    }
    return true;
}

/* Missão avulsa: o jogador escolhe qual das 4 avaliações fazer. */
static bool escolherEExecutarAvaliacao(Jogador *jogador)
{
    printf("\nAvaliações disponíveis:\n");
    for (int sessao = 0; sessao < NUM_QUIZ_SESSIONS; sessao++) {
        bool concluida = (jogador->progresso.quiz_done >> sessao) & 1u;
        printf("  %d) %s%s\n", sessao + 1, quiz_session_title(sessao), concluida ? "  (concluída)" : "");
    }

    int escolha = lerOpcaoNumerica("Qual avaliação fazer? (1-4): ", 1, NUM_QUIZ_SESSIONS);
    if (escolha == ENTRADA_ENCERRADA) {
        return false;
    }
    return executarAvaliacao(jogador, escolha - 1);
}

/* Maior aprovação menos a menor entre os bairros, para a coluna pedida da matriz. */
static int calcularDisparidade(int taxas[][2], int coluna)
{
    int maior = taxas[0][coluna];
    int menor = taxas[0][coluna];

    for (int bairro = 1; bairro < NUM_BAIRROS; bairro++) {
        if (taxas[bairro][coluna] > maior) maior = taxas[bairro][coluna];
        if (taxas[bairro][coluna] < menor) menor = taxas[bairro][coluna];
    }
    return maior - menor;
}

/* Mini-jogo de viés (Ato 3). O jogador monta o conjunto de treino da NÓVA:
 *  - usar a coluna "bairro"? usar o CEP? corrigir os rótulos históricos?
 * Matriz resultado[bairro][0] = aprovação antes, [1] = aprovação depois.
 * O CEP é um "proxy" do bairro: tirar só uma das colunas não basta.
 * Corrigir os rótulos históricos ataca a causa do viés. */
static bool executarMinijogoVies(Jogador *jogador)
{
    int resultado[NUM_BAIRROS][2];

    printf("\n============================================================\n");
    printf(" MINI-JOGO: o viés da NÓVA\n");
    printf("============================================================\n");
    printf("A NÓVA aprova crédito conforme o bairro. Monte o novo conjunto de treino.\n\n");

    RespostaSimNao usarBairro = perguntarSimNao("Manter a coluna 'bairro' nos dados? (S/N): ");
    if (usarBairro == RESPOSTA_ENCERRADA) return false;
    RespostaSimNao usarCep = perguntarSimNao("Manter a coluna 'CEP' nos dados? (S/N): ");
    if (usarCep == RESPOSTA_ENCERRADA) return false;
    RespostaSimNao corrigir = perguntarSimNao("Corrigir os rótulos históricos de aprovação? (S/N): ");
    if (corrigir == RESPOSTA_ENCERRADA) return false;

    /* Preenche a matriz: coluna 0 = antes, coluna 1 = depois da simulação. */
    for (int bairro = 0; bairro < NUM_BAIRROS; bairro++) {
        resultado[bairro][0] = BAIRROS[bairro].taxaHistorica;
        if (corrigir == RESPOSTA_SIM) {
            resultado[bairro][1] = BAIRROS[bairro].taxaEquilibrada;
        } else if (usarBairro == RESPOSTA_NAO && usarCep == RESPOSTA_NAO) {
            /* sem proxies o viés cai pela metade, mas a causa continua nos rótulos */
            resultado[bairro][1] = (BAIRROS[bairro].taxaHistorica + BAIRROS[bairro].taxaEquilibrada) / 2;
        } else {
            resultado[bairro][1] = BAIRROS[bairro].taxaHistorica;
        }
    }

    printf("\n  Bairro        Antes   Depois\n");
    for (int bairro = 0; bairro < NUM_BAIRROS; bairro++) {
        printf("  %-12s  %3d%%    %3d%%\n", BAIRROS[bairro].nome, resultado[bairro][0], resultado[bairro][1]);
    }

    int disparidadeAntes = calcularDisparidade(resultado, 0);
    int disparidadeDepois = calcularDisparidade(resultado, 1);
    bool resolvido = disparidadeDepois <= MARGEM_VIES_OK;
    int ganho = resolvido ? 8 : (disparidadeDepois < disparidadeAntes ? 2 : -6);

    printf("\nDiferença entre bairros: %d pontos -> %d pontos.\n", disparidadeAntes, disparidadeDepois);
    if (resolvido) {
        printf("O viés foi corrigido na causa. A NÓVA passa a tratar os bairros de forma parecida.\n");
    } else if (disparidadeDepois < disparidadeAntes) {
        printf("Melhorou, mas o viés continua: os rótulos históricos ainda carregam a discriminação.\n");
    } else {
        printf("Nada mudou: o modelo continua aprendendo a discriminar pelo bairro (ou pelo CEP).\n");
    }

    jogador->progresso.bias_played = 1;
    jogador->progresso.bias_solved = resolvido ? 1 : 0;
    progress_add_trust(&jogador->progresso, ganho);
    printf("Confiança Pública %+d -> ", ganho);
    exibirBarraConfianca(jogador->progresso.trust);
    return true;
}

/* Missão principal: percorre os 4 atos. Em cada ato:
 * abertura, (mini-jogo no ato 3), chamados do ato e avaliação. No fim, calcula o final.
 * Devolve false só se o teclado fechou no meio. */
static bool executarJornada(Jogador *jogador)
{
    reiniciarCampanha(jogador);

    for (int ato = 1; ato <= NUM_ACTS; ato++) {
        printf("\n############################################################\n");
        printf("  %s\n", act_title(ato));
        printf("############################################################\n");
        printf("%s\n", INTRODUCAO_ATO[ato - 1]);
        if (!esperarEnter()) return false;

        if (ato == 3 && !executarMinijogoVies(jogador)) return false;

        /* atende todos os chamados que pertencem a este ato */
        for (int id = 0; id < NUM_CALLS; id++) {
            const Call *chamado = call_get(id);
            if (chamado != NULL && chamado->act == ato) {
                if (!executarChamado(jogador, id)) return false;
                if (!esperarEnter()) return false;
            }
        }

        if (!executarAvaliacao(jogador, ato - 1)) return false;
        progress_complete_act(&jogador->progresso, ato);
        exibirResumoAto(jogador, ato);
    }

    jogador->progresso.ending = decisions_compute_ending(&jogador->progresso);
    exibirFinal(jogador);
    return true;
}

/* =====================================================================
 * CONTROLE DE FLUXO
 * ===================================================================== */

/* Mostra o menu, valida a opção e decide o próximo estado (switch-case). */
static EstadoJogo tratarMenu(Jogador *jogador)
{
    exibirMenu();
    int opcao = lerOpcaoNumerica("Escolha uma opção (0-5): ", 0, OPCAO_ULTIMA);

    if (opcao == ENTRADA_ENCERRADA) {
        return ESTADO_SAIR;
    }

    switch ((OpcaoMenu)opcao) {
    case OPCAO_JORNADA:
        return ESTADO_JOGANDO;
    case OPCAO_CHAMADOS:
        return executarRotinaDeChamados(jogador) ? ESTADO_FIM_DE_JOGO : ESTADO_SAIR;
    case OPCAO_AVALIACAO:
        return escolherEExecutarAvaliacao(jogador) ? ESTADO_FIM_DE_JOGO : ESTADO_SAIR;
    case OPCAO_DIFICULDADE:
        escolherDificuldade(jogador);
        return entradaEncerrada ? ESTADO_SAIR : ESTADO_MENU;
    case OPCAO_STATUS:
        exibirStatus(jogador);
        return ESTADO_MENU;
    case OPCAO_SAIR:
    default:
        return ESTADO_SAIR;
    }
}

/* Depois de qualquer missão: jogar novamente (volta ao menu) ou sair. */
static EstadoJogo tratarFimDeJogo(void)
{
    RespostaSimNao resposta = perguntarSimNao("\nDeseja jogar novamente? (S = voltar ao menu, N = sair): ");

    switch (resposta) {
    case RESPOSTA_SIM:
        return ESTADO_MENU;
    case RESPOSTA_NAO:
    case RESPOSTA_ENCERRADA:
    default:
        return ESTADO_SAIR;
    }
}


static void configurarConsole(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
}