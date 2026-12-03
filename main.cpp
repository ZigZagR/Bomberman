#include <iostream>
#include <fstream>
#include <chrono>
#include <thread>
#include <string>
#include <sstream>
#include <iomanip>
#include <cstdlib>
#include <ctime>
#include <cctype>
#include <conio.h>
#include <limits>
#include <type_traits>
#include <windows.h>

using namespace std;

// ===================== CONST ========================
const int CICLO_MS = 33;	  // ~30 FPS (ritmo do jogo)
const int DELAY_MS = 150;	  // delay minimo entre passos de cada jogador
const int KABOOM_MS = 3000;	  // pavio da bomba (3 segundos)
const int FOGO_MS = 500;	  // tempo que o fogo permanece ativo
const int ROUND_MS = 120000;  // duracao maxima do round (2 minutos)
const int ALCANCE_PADRAO = 2; // alcance padrao da explosao
const int MAX_BOMBAS = 3;	  // maximo de bombas ativas por jogador

// ===================== CONSTANTES MAPA =====================
const char PAREDE = '#';
const char BLOCO = '+';
const char VAZIO = '.';
const char P1 = '1';
const char P2 = '2';

// ===================== STRUCTS =====================

struct Mapa
{
	int l, c;
	int linhaInicial[2], colunaInicial[2];
	string titulo;
	char **grid; // matriz dinamica
};

struct Bomba
{
	int l, c;
	int dono;			  // 0 (Player 1) ou 1 (Player 2)
	int range;			  // default 2
	long long colocadaEm; // momento plantada
};

struct Chama
{
	int l, c;
	long long colocadaEm; // momento fogo
};

struct Player
{
	string nome;
	int l, c;
	bool vivo;
	int vitorias;
	long long proximoPassoEm; // momento prox passo
};

struct Game
{
	Mapa mapa;
	int mapaId;
	Player p[2];

	Bomba *bombas;
	int bombasAtivas, bombaCap;

	Chama *chamas;
	int chamasAtivas, chamaCap;

	int round;			   // 1 a 3
	long long comecoRound; // ms em que o round atual comecou
	long long gameClock;   // tempo acumulado em ms (sem contar pausas)
	bool pausado;
	bool abandonou;
	bool teclaPAnterior;
	bool teclaEscapeAnterior;
	bool teclaEnterAnterior;
	long long ultimoUpdate; // ultima marcacao no tempo real
};

struct RegistroHistorico
{
	string nome1, nome2;
	int mapaId, vitorias1, vitorias2, segundos;
};

struct RankingJogador
{
	string nome;
	int vitorias;
};

// ============================================================================
// PROTOTÓTIPOS
// ============================================================================

// --- Templates ---
template <typename T>
void cresceVetor(T *&vetor, int &cap, int qtd);
template <typename T>
void removeDoVetor(T *vetor, int &qtd, int index);
template <typename T>
bool leCelulas(ifstream &f, Mapa &m, string &erro);

// --- Alloc ---
char **criaMatriz(int l, int c);
void liberaMatriz(char **m, int l);

// --- Tempo ---
long long agoraMs();
void atualizaRelogio(Game &g);
void alternaPausa(Game &g);

// --- Mapa ---
int *listaMapas(int &total);
bool carregaMapa(int id, Mapa &m, string &erro);
void liberaMapa(Mapa &m);

// --- Historico ---
bool salvaHistorico(const Game &g, string &erro);
RegistroHistorico *carregaHistorico(int &total, int &invalidos, bool &arquivoExiste, string &erro);
void exibeHistorico(const RegistroHistorico *h, int total, int mapa, const int *mapas, int totalMapas, int invalidos);
bool interpretaRegistro(const string &linha, RegistroHistorico &registro);

// --- Movimento e Colisao ---
bool podeAndar(const Game &g, int idPlayer, int nl, int nc);
void movePlayer(Game &g, int idPlayer, int dl, int dc);

// --- Bombas e Chamas ---
int contaBombas(const Game &g, int idPlayer);
void colocaBomba(Game &g, int idPlayer);
void adicionaChama(Game &g, int l, int c);
void explodeBomba(Game &g, int indexBomba);
void atualizaBombas(Game &g);
void atualizaChamas(Game &g);
void verificaDanoFogo(Game &g);

// --- Input ---
void leTeclas(Game &g);

// --- Desenho ---
void posicionaCursor(int x, int y);
void desenhaHUD(const Game &g);
void desenha(const Game &g);

// --- Controle do Jogo / Rodada ---
bool iniciaRound(Game &g, string &erro);
void finalizaRound(Game &g);
bool verificaFimRound(const Game &g);
void executaPartida(Game *g);

// --- Menus ---
int exibeMenu();
void desenhaLogoBomberman();
bool selecionaMapa(int &mapaEscolhido);
void exibeTelaFinal(const Game &g, bool partidaConcluida, bool abandonada, const string &erro);
void menuJogar();
void menuHistorico();
void menuRanking();
void menuComoJogar();
void menuSobre();
bool leInteiro(const string &mensagem, int &valor);
bool leNomeJogador(const string &mensagem, string &nome);
void limpaBufferEntrada();
void aguardaEnter();

// ===================== ALLOC (TEMPLATES) ============

// Dobra a capacidade do vetor quando estiver cheio (Bombas e Chamas)
template <typename T>
void cresceVetor(T *&vetor, int &cap, int qtd)
{
	int novaCap = 0;
	if (cap == 0)
	{
		novaCap = 2;
	}
	else
	{
		novaCap = cap * 2;
	}
	T *novoVetor = new T[novaCap]; // cria novo

	for (int i = 0; i < qtd; i++) // copia os elementos usados
	{
		novoVetor[i] = vetor[i];
	}

	delete[] vetor;	   // expurga
	vetor = novoVetor; // muda pra onde aponta
	cap = novaCap;
}

// Remove elemento do vetor trocando com o ultimo elemento
template <typename T>
void removeDoVetor(T *vetor, int &qtd, int index)
{
	vetor[index] = vetor[qtd - 1];
	qtd--;
}

char **criaMatriz(int l, int c)
{
	char **m = new char *[l];
	for (int i = 0; i < l; i++)
	{
		m[i] = new char[c];
	}
	return m;
}

void liberaMatriz(char **m, int l)
{
	if (m == nullptr)
		return;
	for (int i = 0; i < l; i++)
	{
		delete[] m[i];
	}
	delete[] m;
}

// ===================== TEMPO ========================

// Retorna steady_clock em ms
long long agoraMs()
{
	using namespace chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); // usa epoch pra evitar problema com a pausa dps
}

// Se n pausou, atualiza relógio
void atualizaRelogio(Game &g)
{
	long long agora = agoraMs();
	if (!g.pausado)
	{
		g.gameClock += (agora - g.ultimoUpdate); // fica 0 quando despausa
	}
	g.ultimoUpdate = agora;
}

// Alterna a pausa
void alternaPausa(Game &g)
{
	g.pausado = !g.pausado;
	g.ultimoUpdate = agoraMs();
}

// ===================== MAPA =======================

// Lista os IDs dos arquivos mapa_N.txt encontrados na pasta mapas
int *listaMapas(int &total)
{
	total = 0;
	int capacidade = 0;
	int *ids = nullptr;

	for (long long id = 1; id <= numeric_limits<int>::max(); id++)
	{
		string caminho = "mapas\\mapa_" + to_string(id) + ".txt";
		DWORD atributos = GetFileAttributesA(caminho.c_str());
		if (atributos == INVALID_FILE_ATTRIBUTES ||
			(atributos & FILE_ATTRIBUTE_DIRECTORY) != 0)
		{
			break;
		}

		if (total >= capacidade)
		{
			cresceVetor(ids, capacidade, total);
		}
		ids[total] = static_cast<int>(id);
		total++;
	}

	return ids;
}

char converteParaChar(char c)
{
	if (c == PAREDE || c == BLOCO || c == VAZIO || c == P1 || c == P2)
	{
		return c;
	}
	return '?'; // caractere inválido
}

char converteParaChar(int n)
{
	switch (n)
	{
	case 0:
		return VAZIO; // vazio
	case 1:
		return PAREDE; // parede
	case 2:
		return BLOCO; // bloco destrutível
	case 3:
		return P1; // Jogador 1
	case 4:
		return P2; // Jogador 2
	default:
		return '?'; // numero invalido
	}
}

// Template pra ler Char e Int
template <typename T>
bool leCelulas(ifstream &f, Mapa &m, string &erro)
{
	int qtdP1 = 0, qtdP2 = 0;

	for (int i = 0; i < m.l; i++)
	{
		string linha;
		if (!getline(f, linha))
		{
			erro = "Faltam linhas de celulas";
			liberaMatriz(m.grid, m.l);
			m.grid = nullptr;
			return false;
		}

		if (is_same<T, char>::value && static_cast<int>(linha.size()) != m.c)
		{
			erro = "Quantidade de celulas diferente da largura do mapa";
			liberaMatriz(m.grid, m.l);
			m.grid = nullptr;
			return false;
		}

		istringstream valoresLinha(linha);
		for (int j = 0; j < m.c; j++)
		{
			T valor;
			if (!(valoresLinha >> valor))
			{
				erro = "Faltam celulas";
				liberaMatriz(m.grid, m.l);
				m.grid = nullptr;
				return false;
			}

			char c = converteParaChar(valor);
			if (c == '?')
			{
				erro = "Celula invalida";
				liberaMatriz(m.grid, m.l);
				m.grid = nullptr;
				return false;
			}

			//  P1
			if (c == P1)
			{
				m.linhaInicial[0] = i;
				m.colunaInicial[0] = j;
				qtdP1++;
				c = VAZIO; // celula vazia no mapa vira .
			}
			// P2
			else if (c == P2)
			{
				m.linhaInicial[1] = i;
				m.colunaInicial[1] = j;
				qtdP2++;
				c = VAZIO;
			}
			m.grid[i][j] = c;
		}

		string extra;
		if (valoresLinha >> extra)
		{
			erro = "Ha celulas extras na linha";
			liberaMatriz(m.grid, m.l);
			m.grid = nullptr;
			return false;
		}
	}

	if (qtdP1 != 1 || qtdP2 != 1)
	{
		erro = "Mapa deve ter exatamente um P1 e um P2";
		liberaMatriz(m.grid, m.l);
		m.grid = nullptr;
		return false;
	}

	string extra;
	if (f >> extra)
	{
		erro = "Ha dados extras apos as celulas do mapa";
		liberaMatriz(m.grid, m.l);
		m.grid = nullptr;
		return false;
	}

	return true;
}

// Abre mapa{id}.txt, aloca memoria e valida dimensoes e jogadores
bool carregaMapa(int id, Mapa &m, string &erro)
{
	string caminho = "mapas/mapa_" + to_string(id) + ".txt";
	ifstream f(caminho);
	if (!f.is_open())
	{
		erro = "Arquivo nao encontrado";
		return false;
	}

	Mapa novo{};
	char formato;
	if (!(f >> novo.l >> novo.c >> formato))
	{
		erro = "Cabecalho ausente ou invalido";
		return false;
	}

	string restoCabecalho;
	getline(f, restoCabecalho);
	if (restoCabecalho.find_first_not_of(" \t\r") != string::npos)
	{
		erro = "Cabecalho contem dados extras";
		return false;
	}

	if (!getline(f, novo.titulo) || novo.titulo.empty())
	{
		erro = "Titulo ausente";
		return false;
	}

	if (!(novo.l >= 5 && novo.c >= 5))
	{
		erro = "Tamanho invalido";
		return false;
	}

	if (!(formato == 'C' || formato == 'c' || formato == 'N' || formato == 'n'))
	{
		erro = "Formato invalido";
		return false;
	}

	novo.grid = criaMatriz(novo.l, novo.c);

	bool carregado = false;
	if (formato == 'C' || formato == 'c')
	{
		carregado = leCelulas<char>(f, novo, erro);
	}
	else
	{
		carregado = leCelulas<int>(f, novo, erro);
	}

	if (!carregado)
	{
		return false;
	}

	int dL[4] = {-1, 1, 0, 0};
	int dC[4] = {0, 0, -1, 1};
	for (int p = 0; p < 2; p++)
	{
		int celulasLivres = 1;
		for (int i = 0; i < 4; i++)
		{
			int nl = novo.linhaInicial[p] + dL[i];
			int nc = novo.colunaInicial[p] + dC[i];
			if (nl >= 0 && nl < novo.l && nc >= 0 && nc < novo.c &&
				novo.grid[nl][nc] == VAZIO)
			{
				celulasLivres++;
			}
		}

		if (celulasLivres < 3)
		{
			erro = "Jogador precisa de pelo menos tres celulas livres proximas";
			liberaMapa(novo);
			return false;
		}
	}

	liberaMapa(m);
	m = novo;
	return true;
}

// Libera memória
void liberaMapa(Mapa &m)
{
	liberaMatriz(m.grid, m.l);
	m.grid = nullptr;
}

// ===================== HISTORICO =======================

bool interpretaRegistro(const string &linha, RegistroHistorico &registro)
{
	string campos[6];
	istringstream entrada(linha);

	for (int i = 0; i < 5; i++)
	{
		if (!getline(entrada, campos[i], ','))
		{
			return false;
		}
	}
	if (!getline(entrada, campos[5]))
	{
		return false;
	}

	for (int i = 0; i < 2; i++)
	{
		if (campos[i].empty() || campos[i].size() > 10)
		{
			return false;
		}
		for (size_t j = 0; j < campos[i].size(); j++)
		{
			if (isspace(static_cast<unsigned char>(campos[i][j])))
			{
				return false;
			}
		}
	}

	int valores[4];
	for (int i = 0; i < 4; i++)
	{
		istringstream numero(campos[i + 2]);
		char extra;
		if (!(numero >> valores[i]) || (numero >> extra))
		{
			return false;
		}
	}

	if (valores[0] < 1 || valores[1] < 0 || valores[1] > 3 ||
		valores[2] < 0 || valores[2] > 3 || valores[3] < 0)
	{
		return false;
	}

	registro.nome1 = campos[0];
	registro.nome2 = campos[1];
	registro.mapaId = valores[0];
	registro.vitorias1 = valores[1];
	registro.vitorias2 = valores[2];
	registro.segundos = valores[3];
	return true;
}

// Salva linha no formato: nome1,nome2,mapa,vitorias1,vitorias2,segundos
bool salvaHistorico(const Game &g, string &erro)
{
	if (g.p[0].nome.empty() || g.p[1].nome.empty() ||
		g.p[0].nome.size() > 10 || g.p[1].nome.size() > 10 ||
		g.p[0].nome.find(',') != string::npos || g.p[1].nome.find(',') != string::npos)
	{
		erro = "Nome invalido para o formato CSV";
		return false;
	}

	ofstream f("historico.csv", ios::app);
	if (!f.is_open())
	{
		erro = "Nao foi possivel abrir historico.csv para escrita";
		return false;
	}

	f << g.p[0].nome << "," << g.p[1].nome << "," << g.mapaId << ","
	  << g.p[0].vitorias << "," << g.p[1].vitorias << "," << g.gameClock / 1000 << "\n";

	if (!f.good())
	{
		erro = "Falha ao gravar historico.csv";
		return false;
	}

	return true;
}

// Conta registros validos, aloca o vetor exato e o preenche
RegistroHistorico *carregaHistorico(int &total, int &invalidos, bool &arquivoExiste, string &erro)
{
	total = 0;
	invalidos = 0;
	arquivoExiste = false;
	erro.clear();

	ifstream f("historico.csv");
	if (!f.is_open())
	{
		return nullptr;
	}
	arquivoExiste = true;

	string linha;
	RegistroHistorico registro;
	while (getline(f, linha))
	{
		if (interpretaRegistro(linha, registro))
		{
			total++;
		}
		else
		{
			invalidos++;
		}
	}

	if (f.bad())
	{
		erro = "Falha ao ler historico.csv";
		total = 0;
		return nullptr;
	}

	if (total == 0)
	{
		return nullptr;
	}

	RegistroHistorico *historico = new RegistroHistorico[total];
	f.close();
	f.open("historico.csv");
	if (!f.is_open())
	{
		delete[] historico;
		erro = "Nao foi possivel reabrir historico.csv";
		total = 0;
		return nullptr;
	}

	int indice = 0;
	while (getline(f, linha))
	{
		if (interpretaRegistro(linha, registro))
		{
			if (indice >= total)
			{
				delete[] historico;
				erro = "historico.csv mudou durante a leitura";
				total = 0;
				return nullptr;
			}
			historico[indice] = registro;
			indice++;
		}
	}

	if (f.bad() || indice != total)
	{
		delete[] historico;
		erro = "Falha ao carregar os registros de historico.csv";
		total = 0;
		return nullptr;
	}

	return historico;
}

// Mostra o total e as dez partidas mais recentes do mapa selecionado
void exibeHistorico(const RegistroHistorico *h, int total, int mapa, const int *mapas, int totalMapas, int invalidos)
{
	cout << "\n========== HISTORICO DE PARTIDAS ==========\n\n";
	cout << "TOTAL DE PARTIDAS: " << total << "\n\n";
	for (int i = 0; i < totalMapas; i++)
	{
		if (mapas[i] == mapa)
		{
			cout << " [>" << mapa << "<] ";
		}
		else
		{
			cout << " [" << mapas[i] << "] ";
		}
	}

	cout << "\n\n========= ULTIMAS 10 - MAPA " << mapa << " =========\n\n";
	cout << left << setw(6) << "POS"
		 << setw(12) << "JOGADOR 1"
		 << setw(12) << "JOGADOR 2"
		 << right << setw(10) << "VITORIAS"
		 << setw(10) << "SEGUNDOS" << endl;
	cout << "--------------------------------------------------" << endl;

	int partidasDoMapa = 0;
	for (int i = 0; i < total; i++)
	{
		if (h[i].mapaId == mapa)
		{
			partidasDoMapa++;
		}
	}

	int inicio = partidasDoMapa > 10 ? partidasDoMapa - 10 : 0;
	int encontradas = 0;
	int posicao = 0;
	for (int i = 0; i < total && posicao < 10; i++)
	{
		if (h[i].mapaId != mapa)
		{
			continue;
		}
		if (encontradas++ < inicio)
		{
			continue;
		}

		posicao++;
		string vitorias = to_string(h[i].vitorias1) + "-" + to_string(h[i].vitorias2);
		cout << left << setw(6) << (to_string(posicao) + ".")
			 << setw(12) << h[i].nome1
			 << setw(12) << h[i].nome2
			 << right << setw(10) << vitorias
			 << setw(10) << h[i].segundos << endl;
	}

	if (posicao == 0)
	{
		cout << "Nenhum resultado registrado." << endl;
	}
	if (invalidos > 0)
	{
		cout << invalidos << " registro(s) invalido(s) ignorado(s)." << endl;
	}

	cout << "\n--------------------------------------------------\n";
	cout << "A/D ou W/S ou SETAS: trocar mapa | ESC: voltar\n";
	cout << right;
}

// ===================== MOVIMENTO ====================

// Checa colisoes com paredes, blocos, bombas ou o outro jogador
bool podeAndar(const Game &g, int idPlayer, int nl, int nc)
{
	// Retorna false se (nl, nc) for parede (#), bloco (+), tiver bomba ativa ou for a posição atual do outro jogador.
	if (nl < 0 || nl >= g.mapa.l || nc < 0 || nc >= g.mapa.c)
		return false; // fora do mapa

	char celula = g.mapa.grid[nl][nc];

	if (celula == PAREDE || celula == BLOCO)
		return false; // parede ou bloco

	for (int i = 0; i < g.bombasAtivas; i++)
	{
		if (g.bombas[i].l == nl && g.bombas[i].c == nc)
		{
			return false; // bomba ativa
		}
	}

	int outroPlayer = (idPlayer == 0) ? 1 : 0; // jogador oposto

	if (g.p[outroPlayer].vivo && g.p[outroPlayer].l == nl && g.p[outroPlayer].c == nc)
	{
		return false; // outro jogador
	}

	return true;
}

// Movo player, verifica delay 150ms e colisão
void movePlayer(Game &g, int idPlayer, int dl, int dc)
{
	if (!g.p[idPlayer].vivo)
		return;

	int nl = g.p[idPlayer].l + dl;
	int nc = g.p[idPlayer].c + dc;
	if (g.gameClock >= g.p[idPlayer].proximoPassoEm && podeAndar(g, idPlayer, nl, nc))
	{
		g.p[idPlayer].l += dl;
		g.p[idPlayer].c += dc;
		g.p[idPlayer].proximoPassoEm = g.gameClock + DELAY_MS; // atualiza o delay de 150ms
	}
}

// ===================== BOMBAS =======================

// Conta bombas do player 1 ou 2
int contaBombas(const Game &g, int idPlayer)
{
	int total = 0;
	for (int i = 0; i < g.bombasAtivas; i++)
	{
		if (g.bombas[i].dono == idPlayer)
			total++;
	}
	return total;
}

// Planta bomba se o jogador tiver menos de 3 ativas e celula vazia
void colocaBomba(Game &g, int idPlayer)
{
	if (!g.p[idPlayer].vivo)
		return;

	char celula = g.mapa.grid[g.p[idPlayer].l][g.p[idPlayer].c];
	bool bombaNaCelula = false;
	for (int i = 0; i < g.bombasAtivas; i++)
	{
		if (g.bombas[i].l == g.p[idPlayer].l && g.bombas[i].c == g.p[idPlayer].c)
		{
			bombaNaCelula = true;
			break;
		}
	}

	if (contaBombas(g, idPlayer) < MAX_BOMBAS && celula == VAZIO && !bombaNaCelula)
	{
		if (g.bombasAtivas >= g.bombaCap)
		{
			cresceVetor(g.bombas, g.bombaCap, g.bombasAtivas);
		}
		g.bombas[g.bombasAtivas].l = g.p[idPlayer].l;
		g.bombas[g.bombasAtivas].c = g.p[idPlayer].c;
		g.bombas[g.bombasAtivas].dono = idPlayer;
		g.bombas[g.bombasAtivas].range = ALCANCE_PADRAO;
		g.bombas[g.bombasAtivas].colocadaEm = g.gameClock;
		g.bombasAtivas++;
	}
}

// Adiciona uma chama ao vetor dinamico de chamas
void adicionaChama(Game &g, int l, int c)
{
	if (g.chamasAtivas >= g.chamaCap)
	{
		cresceVetor(g.chamas, g.chamaCap, g.chamasAtivas);
	}
	g.chamas[g.chamasAtivas].l = l;
	g.chamas[g.chamasAtivas].c = c;
	g.chamas[g.chamasAtivas].colocadaEm = g.gameClock;
	g.chamasAtivas++;
}

// Explode bomba em cruz, quebra blocos, cria chamas e gera reacao em cadeia
void explodeBomba(Game &g, int indexBomba)
{
	Bomba bomba = g.bombas[indexBomba];
	int l = bomba.l;
	int c = bomba.c;
	removeDoVetor(g.bombas, g.bombasAtivas, indexBomba);

	// chama do centro
	adicionaChama(g, l, c);
	// Cima, Baixo, Esquerda, Direita
	int dL[4] = {-1, 1, 0, 0};
	int dC[4] = {0, 0, -1, 1};

	for (int i = 0; i < 4; i++)
	{
		for (int r = 1; r <= bomba.range; r++)
		{
			int nl = l + (dL[i] * r);
			int nc = c + (dC[i] * r);

			if (nl < 0 || nl >= g.mapa.l || nc < 0 || nc >= g.mapa.c)
			{
				break; // fora do mapa
			}

			char celula = g.mapa.grid[nl][nc];

			if (celula == PAREDE)
				break; // indestrutível

			if (celula == BLOCO)
			{
				g.mapa.grid[nl][nc] = VAZIO; // destrói bloco
				adicionaChama(g, nl, nc);
				break; // chama para ali
			}

			if (celula == VAZIO)
			{
				adicionaChama(g, nl, nc); // normal
			}

			for (int b = 0; b < g.bombasAtivas; b++)
			{
				if (g.bombas[b].l == nl && g.bombas[b].c == nc)
				{
					explodeBomba(g, b); // reação em cadeia
					break;
				}
			}
		}
	}
}

// KABOOM
void atualizaBombas(Game &g)
{
	for (int i = 0; i < g.bombasAtivas; i++)
	{
		if (g.gameClock - g.bombas[i].colocadaEm >= KABOOM_MS)
		{
			explodeBomba(g, i);
			i--; // a bomba remove do vetor
		}
	}
}

// Remove chamas que passaram de FOGO_MS
void atualizaChamas(Game &g)
{
	for (int i = 0; i < g.chamasAtivas; i++)
	{
		if (g.gameClock - g.chamas[i].colocadaEm >= FOGO_MS)
		{
			removeDoVetor(g.chamas, g.chamasAtivas, i);
			i--; // a chama remove do vetor
		}
	}
}

void verificaDanoFogo(Game &g)
{
	// Player vivo = false se tiver na chama
	for (int i = 0; i < g.chamasAtivas; i++)
	{
		for (int p = 0; p < 2; p++)
		{
			if (g.p[p].vivo && g.p[p].l == g.chamas[i].l && g.p[p].c == g.chamas[i].c)
			{
				g.p[p].vivo = false;
			}
		}
	}
}

// ===================== INPUT =======================

// Le as teclas simultaneamente via GetAsyncKeyState (sem getch)
void leTeclas(Game &g)
{
	bool teclaP = (GetAsyncKeyState('P') & 0x8000) != 0;
	if (teclaP && !g.teclaPAnterior)
	{
		alternaPausa(g);
	}
	g.teclaPAnterior = teclaP;

	bool teclaEsc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
	if (teclaEsc && !g.teclaEscapeAnterior)
	{
		bool pausadoAntes = g.pausado;
		g.pausado = true;

		limpaBufferEntrada();
		string resposta;
		cout << "\nDeseja abandonar a partida? (S/N): " << flush;
		while (getline(cin, resposta) && resposta != "S" && resposta != "s" &&
			   resposta != "N" && resposta != "n")
		{
			cout << "Digite S para sim ou N para nao: ";
		}

		if (resposta == "S" || resposta == "s")
		{
			g.abandonou = true;
		}
		g.pausado = pausadoAntes;
		g.ultimoUpdate = agoraMs();
	}
	g.teclaEscapeAnterior = teclaEsc;

	if (g.pausado || g.abandonou)
	{
		g.teclaEnterAnterior = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
		return;
	}

	bool teclaEnter = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
	bool apertouEnter = teclaEnter && !g.teclaEnterAnterior;
	g.teclaEnterAnterior = teclaEnter;

	// P1: W, A, S, D, F (bomba)
	if (GetAsyncKeyState('W') & 0x8000)
	{
		movePlayer(g, 0, -1, 0);
	}
	else if (GetAsyncKeyState('A') & 0x8000)
	{
		movePlayer(g, 0, 0, -1);
	}
	else if (GetAsyncKeyState('S') & 0x8000)
	{
		movePlayer(g, 0, 1, 0);
	}
	else if (GetAsyncKeyState('D') & 0x8000)
	{
		movePlayer(g, 0, 0, 1);
	}
	else if (GetAsyncKeyState('F') & 0x8000)
	{
		colocaBomba(g, 0);
	}

	// P2: setas e Enter (bomba)
	if (GetAsyncKeyState(VK_UP) & 0x8000)
	{
		movePlayer(g, 1, -1, 0);
	}
	else if (GetAsyncKeyState(VK_DOWN) & 0x8000)
	{
		movePlayer(g, 1, 1, 0);
	}
	else if (GetAsyncKeyState(VK_LEFT) & 0x8000)
	{
		movePlayer(g, 1, 0, -1);
	}
	else if (GetAsyncKeyState(VK_RIGHT) & 0x8000)
	{
		movePlayer(g, 1, 0, 1);
	}
	if (apertouEnter)
	{
		colocaBomba(g, 1);
	}
}

// ===================== DESENHO =====================

// Move o cursor sem limpar a tela inteira (evita flicker / piscar)
void posicionaCursor(int x, int y)
{
	COORD c;
	c.X = (SHORT)x;
	c.Y = (SHORT)y;
	SetConsoleCursorPosition(GetStdHandle(STD_OUTPUT_HANDLE), c);
}

// Mostra placar, nomes, bombas disponiveis e tempo restante mm:ss
void desenhaHUD(const Game &g)
{
	long long tempoDecorrido = g.gameClock - g.comecoRound;
	long long tempoRestanteMs = ROUND_MS - tempoDecorrido;
	if (tempoRestanteMs < 0)
		tempoRestanteMs = 0;

	int totalSegundos = tempoRestanteMs / 1000;
	int min = totalSegundos / 60;
	int seg = totalSegundos % 60;

	int bombasP1 = MAX_BOMBAS - contaBombas(g, 0);
	int bombasP2 = MAX_BOMBAS - contaBombas(g, 1);

	cout << "======================================================" << endl;
	cout << "  RODADA: " << g.round << "/3   |   TEMPO RESTANTE: ";
	if (min < 10)
		cout << "0";
	cout << min << ":";
	if (seg < 10)
		cout << "0";
	cout << seg << endl;
	cout << "======================================================" << endl;
	cout << "  [P1] " << g.p[0].nome << " - Vitorias: " << g.p[0].vitorias
		 << " | Bombas: " << bombasP1 << "/" << MAX_BOMBAS << endl;
	cout << "  [P2] " << g.p[1].nome << " - Vitorias: " << g.p[1].vitorias
		 << " | Bombas: " << bombasP2 << "/" << MAX_BOMBAS << endl;
	if (g.pausado)
	{
		cout << "  PAUSADO - pressione P para continuar" << endl;
	}
	cout << "======================================================" << endl;
}

void desenhaCelula(char celula, bool bombaPresente, bool chamaPresente, int jogador)
{
	static const string RESET = "\033[0m";

	if (chamaPresente)
	{
		cout << "\033[1;93;41m ▲ " << RESET;
	}
	else if (bombaPresente)
	{
		cout << "\033[1;30;101m ● " << RESET;
	}
	else if (jogador == 0)
	{
		cout << "\033[1;37;44m ☺ " << RESET;
	}
	else if (jogador == 1)
	{
		cout << "\033[1;37;45m ☻ " << RESET;
	}
	else if (celula == PAREDE)
	{
		cout << "\033[100m   " << RESET;
	}
	else if (celula == BLOCO)
	{
		cout << "\033[30;43m ▒ " << RESET;
	}
	else
	{
		cout << "   ";
	}
}

// Desenha o mapa, jogadores, bombas e chamas
void desenha(const Game &g)
{
	posicionaCursor(0, 0);
	desenhaHUD(g);
	for (int i = 0; i < g.mapa.l; i++)
	{
		for (int j = 0; j < g.mapa.c; j++)
		{
			bool bombaPresente = false;
			for (int b = 0; b < g.bombasAtivas; b++)
			{
				if (g.bombas[b].l == i && g.bombas[b].c == j)
				{
					bombaPresente = true;
					break;
				}
			}

			bool chamaPresente = false;
			for (int ch = 0; ch < g.chamasAtivas; ch++)
			{
				if (g.chamas[ch].l == i && g.chamas[ch].c == j)
				{
					chamaPresente = true;
					break;
				}
			}

			int jogador = -1;
			for (int p = 0; p < 2; p++)
			{
				if (g.p[p].vivo && g.p[p].l == i && g.p[p].c == j)
				{
					jogador = p;
					break;
				}
			}

			desenhaCelula(g.mapa.grid[i][j], bombaPresente, chamaPresente, jogador);
		}
		cout << endl;
	}

	cout << "\n\033[100m   \033[0m Parede  "
		 << "\033[30;43m ▒ \033[0m Bloco  "
		 << "\033[1;30;101m ● \033[0m Bomba  "
		 << "\033[1;93;41m ▲ \033[0m Fogo\n";
	cout << "\033[1;37;44m ☺ \033[0m P1  "
		 << "\033[1;37;45m ☻ \033[0m P2" << endl;
}

// ===================== CONTROLE DO JOGO =============

// Prepara o round restaurando o mapa original e posicoes
bool iniciaRound(Game &g, string &erro)
{
	finalizaRound(g);
	liberaMapa(g.mapa);

	if (!carregaMapa(g.mapaId, g.mapa, erro))
	{
		return false;
	}

	for (int i = 0; i < 2; i++)
	{
		g.p[i].l = g.mapa.linhaInicial[i];
		g.p[i].c = g.mapa.colunaInicial[i];
		g.p[i].vivo = true;
		g.p[i].proximoPassoEm = g.gameClock;
	}

	g.comecoRound = g.gameClock;
	g.pausado = false;
	g.abandonou = false;
	g.teclaPAnterior = false;
	g.teclaEscapeAnterior = false;
	g.teclaEnterAnterior = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
	g.ultimoUpdate = agoraMs();

	return true;
}

// Libera memoria dinamica de bombas e chamas ao fim do round
void finalizaRound(Game &g)
{
	delete[] g.bombas;
	g.bombas = nullptr;
	g.bombasAtivas = 0;
	g.bombaCap = 0;

	delete[] g.chamas;
	g.chamas = nullptr;
	g.chamasAtivas = 0;
	g.chamaCap = 0;
}

// Condicao de parada: <= 1 jogador vivo ou tempo de 2 min esgotado
bool verificaFimRound(const Game &g)
{
	if (g.abandonou || !g.p[0].vivo || !g.p[1].vivo)
	{
		return true;
	}

	return g.gameClock - g.comecoRound >= ROUND_MS;
}

// Laco principal da partida: recebe Game por ponteiro (requisito do PDF com ->)
void executaPartida(Game *g)
{
	g->ultimoUpdate = agoraMs();

	while (true)
	{
		long long inicioCiclo = agoraMs();

		atualizaRelogio(*g);
		leTeclas(*g);
		if (g->abandonou)
		{
			break;
		}

		if (!g->pausado)
		{
			atualizaBombas(*g);
			atualizaChamas(*g);
			verificaDanoFogo(*g);

			if (verificaFimRound(*g))
			{
				break;
			}
		}

		desenha(*g);

		long long tempoCiclo = agoraMs() - inicioCiclo;
		if (tempoCiclo < CICLO_MS)
		{
			this_thread::sleep_for(chrono::milliseconds(CICLO_MS - tempoCiclo));
		}
	}
}

// ===================== MENU ========================

void desenhaLogoBomberman()
{
	const string AMARELO = "\033[1;33m";
	const string CIANO = "\033[1;36m";
	const string VERMELHO = "\033[1;31m";

	cout << "║" << AMARELO << "   ____   ____  __  __ ____  _____ ____  " << CIANO << " ║\n";
	cout << "║" << AMARELO << "  | __ ) / __ \\|  \\/  | __ )| ____|  _ \\ " << CIANO << " ║\n";
	cout << "║" << AMARELO << "  |  _ \\| |  | | |\\/| |  _ \\|  _| | |_) |" << CIANO << " ║\n";
	cout << "║" << AMARELO << "  | |_) | |__| | |  | | |_) | |___|  _ < " << CIANO << " ║\n";
	cout << "║" << AMARELO << "  |____/ \\____/|_|  |_|____/|_____|_| \\_\\" << CIANO << " ║\n";
	cout << "║" << VERMELHO << "              B O M B E R M A N          " << CIANO << " ║\n";
}

int exibeMenu()
{
	const string RESET = "\033[0m";
	const string CIANO = "\033[1;36m";
	const string VERDE = "\033[1;32m";
	const string VERMELHO = "\033[1;31m";
	const string CINZA = "\033[90m";

	while (true)
	{
		system("cls");
		cout << CIANO;
		cout << "\n╔══════════════════════════════════════════╗\n";
		cout << "║                                          ║\n";
		desenhaLogoBomberman();
		cout << "║                                          ║\n";
		cout << "╠══════════════════════════════════════════╣\n";
		cout << "║                                          ║\n";
		cout << "║   " << VERDE << "[1]" << RESET << "  Jogar" << CIANO << "                             ║\n";
		cout << "║   " << VERDE << "[2]" << RESET << "  Historico" << CIANO << "                         ║\n";
		cout << "║   " << VERDE << "[3]" << RESET << "  Como jogar" << CIANO << "                        ║\n";
		cout << "║   " << VERDE << "[4]" << RESET << "  Sobre" << CIANO << "                             ║\n";
		cout << "║   " << VERDE << "[5]" << RESET << "  Ranking" << CIANO << "                           ║\n";
		cout << "║   " << VERMELHO << "[6]" << RESET << "  Fim" << CIANO << "                               ║\n";
		cout << "║                                          ║\n";
		cout << "╚══════════════════════════════════════════╝\n";
		cout << RESET;

		int opcao;
		if (!leInteiro(CINZA + "  Escolha uma opcao: " + RESET, opcao))
		{
			return 6;
		}
		if (opcao >= 1 && opcao <= 6)
		{
			return opcao;
		}
		cout << VERMELHO << "Opcao invalida." << RESET << endl;
	}
}

bool selecionaMapa(int &mapaEscolhido)
{
	int totalMapas = 0;
	int *mapas = listaMapas(totalMapas);
	if (totalMapas == 0)
	{
		cout << "Nenhum arquivo mapa_N.txt foi encontrado na pasta mapas." << endl;
		delete[] mapas;
		aguardaEnter();
		return false;
	}

	int *mapasValidos = nullptr;
	int qtdValidos = 0;
	int capacidadeValidos = 0;
	Mapa candidato{};

	cout << "\nMapas disponiveis:" << endl;
	for (int i = 0; i < totalMapas; i++)
	{
		string erro;
		if (carregaMapa(mapas[i], candidato, erro))
		{
			cout << mapas[i] << ". " << candidato.titulo << endl;
			if (qtdValidos >= capacidadeValidos)
			{
				cresceVetor(mapasValidos, capacidadeValidos, qtdValidos);
			}
			mapasValidos[qtdValidos] = mapas[i];
			qtdValidos++;
		}
		else
		{
			cout << mapas[i] << ". Indisponivel: " << erro << endl;
		}
	}
	liberaMapa(candidato);
	delete[] mapas;

	if (qtdValidos == 0)
	{
		cout << "Nao ha mapas validos para jogar." << endl;
		delete[] mapasValidos;
		aguardaEnter();
		return false;
	}

	mapaEscolhido = 0;
	while (true)
	{
		if (!leInteiro("Escolha o ID do mapa (0 para aleatorio): ", mapaEscolhido))
		{
			delete[] mapasValidos;
			return false;
		}
		if (mapaEscolhido == 0)
		{
			mapaEscolhido = mapasValidos[rand() % qtdValidos];
			break;
		}

		bool encontrado = false;
		for (int i = 0; i < qtdValidos; i++)
		{
			if (mapasValidos[i] == mapaEscolhido)
			{
				encontrado = true;
				break;
			}
		}
		if (encontrado)
		{
			break;
		}
		cout << "Escolha um ID listado como disponivel." << endl;
	}
	delete[] mapasValidos;
	return true;
}

void menuJogar()
{
	int mapaEscolhido;
	if (!selecionaMapa(mapaEscolhido))
	{
		return;
	}

	Game g{};
	g.mapaId = mapaEscolhido;
	g.p[0].vitorias = 0;
	g.p[1].vitorias = 0;

	if (!leNomeJogador("Nome do jogador 1 (1 a 10 caracteres, sem espacos): ", g.p[0].nome) ||
		!leNomeJogador("Nome do jogador 2 (1 a 10 caracteres, sem espacos): ", g.p[1].nome))
	{
		return;
	}

	bool partidaConcluida = true;
	bool abandonada = false;
	string erroFinal;
	for (int rodada = 1; rodada <= 3 && g.p[0].vitorias < 2 && g.p[1].vitorias < 2; rodada++)
	{
		g.round = rodada;
		string erro;
		if (!iniciaRound(g, erro))
		{
			erroFinal = "Nao foi possivel iniciar a rodada: " + erro;
			partidaConcluida = false;
			break;
		}

		system("cls");
		executaPartida(&g);
		if (g.abandonou)
		{
			abandonada = true;
			partidaConcluida = false;
			break;
		}

		// condição vitória
		if (g.p[0].vivo && !g.p[1].vivo)
		{
			g.p[0].vitorias++;
			cout << g.p[0].nome << " venceu a rodada." << endl;
		}
		else if (g.p[1].vivo && !g.p[0].vivo)
		{
			g.p[1].vitorias++;
			cout << g.p[1].nome << " venceu a rodada." << endl;
		}
		else
		{
			cout << "Rodada empatada; ninguem pontua." << endl;
		}
	}

	if (partidaConcluida)
	{
		string erro;
		if (!salvaHistorico(g, erro))
		{
			erroFinal = "Nao foi possivel salvar o historico: " + erro;
		}
	}

	finalizaRound(g);
	liberaMapa(g.mapa);
	exibeTelaFinal(g, partidaConcluida, abandonada, erroFinal);
}

void exibeTelaFinal(const Game &g, bool partidaConcluida, bool abandonada, const string &erro)
{
	const string RESET = "\033[0m";
	const string AMARELO = "\033[1;33m";
	const string CIANO = "\033[1;36m";
	const string VERDE = "\033[1;32m";
	const string VERMELHO = "\033[1;31m";

	limpaBufferEntrada();
	system("cls");
	cout << CIANO << "\n╔══════════════════════════════════════════╗\n";
	cout << "║                                          ║\n";
	desenhaLogoBomberman();
	cout << "║" << AMARELO << "           F I M  D E  P A R T I D A     " << CIANO << " ║\n";
	cout << "╠══════════════════════════════════════════╣\n";

	auto imprimeLinha = [&](const string &texto, const string &cor)
	{
		cout << "║  " << cor << texto << RESET;
		if (texto.size() < 40)
		{
			cout << string(40 - texto.size(), ' ');
		}
		cout << CIANO << "║" << endl;
	};

	string resultado;
	string corResultado = VERMELHO;
	if (abandonada)
	{
		resultado = "Partida abandonada.";
	}
	else if (!partidaConcluida)
	{
		resultado = "A partida nao foi concluida.";
	}
	else if (g.p[0].vitorias > g.p[1].vitorias)
	{
		resultado = g.p[0].nome + " venceu a partida!";
		corResultado = VERDE;
	}
	else if (g.p[1].vitorias > g.p[0].vitorias)
	{
		resultado = g.p[1].nome + " venceu a partida!";
		corResultado = VERDE;
	}
	else
	{
		resultado = "A partida terminou empatada.";
		corResultado = AMARELO;
	}
	imprimeLinha(resultado, corResultado);
	imprimeLinha("", RESET);
	string placar = "Placar: " + g.p[0].nome + " " + to_string(g.p[0].vitorias) +
					" x " + to_string(g.p[1].vitorias) + " " + g.p[1].nome;
	imprimeLinha(placar, AMARELO);
	cout << "╚══════════════════════════════════════════╝" << RESET << endl;

	if (!erro.empty())
	{
		cout << VERMELHO << erro << RESET << endl;
	}
	if (!abandonada)
	{
		aguardaEnter();
	}
}

void menuHistorico()
{
	int total = 0;
	int invalidos = 0;
	bool arquivoExiste = false;
	string erro;
	RegistroHistorico *historico = carregaHistorico(total, invalidos, arquivoExiste, erro);

	if (!erro.empty())
	{
		cout << "Erro ao carregar o historico: " << erro << endl;
		delete[] historico;
		aguardaEnter();
		return;
	}

	if (!arquivoExiste)
	{
		cout << "Nenhuma partida jogada: o arquivo historico.csv ainda nao existe." << endl;
		aguardaEnter();
		return;
	}

	if (total == 0)
	{
		cout << "Nenhuma partida valida registrada." << endl;
		if (invalidos > 0)
		{
			cout << invalidos << " registro(s) invalido(s) ignorado(s)." << endl;
		}
		delete[] historico;
		aguardaEnter();
		return;
	}

	int totalMapas = 0;
	int *mapas = listaMapas(totalMapas);
	if (totalMapas == 0)
	{
		cout << "Nenhum mapa sequencial foi encontrado na pasta mapas." << endl;
		delete[] historico;
		delete[] mapas;
		aguardaEnter();
		return;
	}

	int indiceMapa = 0;
	while (true)
	{
		system("cls");
		exibeHistorico(historico, total, mapas[indiceMapa], mapas, totalMapas, invalidos);

		int tecla = _getch();
		if (tecla == 27)
		{
			break;
		}

		bool proximo = false;
		bool anterior = false;
		if (tecla == 0 || tecla == 224)
		{
			int seta = _getch();
			proximo = seta == 77 || seta == 80;
			anterior = seta == 75 || seta == 72;
		}
		else
		{
			proximo = tecla == 'D' || tecla == 'd' || tecla == 'S' || tecla == 's';
			anterior = tecla == 'A' || tecla == 'a' || tecla == 'W' || tecla == 'w';
		}

		if (proximo)
		{
			indiceMapa = (indiceMapa + 1) % totalMapas;
		}
		else if (anterior)
		{
			indiceMapa = (indiceMapa + totalMapas - 1) % totalMapas;
		}
	}

	delete[] historico;
	delete[] mapas;
}

int encontraJogadorRanking(const RankingJogador *ranking, int total, const string &nome)
{
	for (int i = 0; i < total; i++)
	{
		if (ranking[i].nome == nome)
		{
			return i;
		}
	}
	return -1;
}

void adicionaVitoriaRanking(RankingJogador *&ranking, int &total, int &capacidade, const string &nome, int vitorias)
{
	if (vitorias == 0)
	{
		return;
	}

	int indice = encontraJogadorRanking(ranking, total, nome);
	if (indice >= 0)
	{
		ranking[indice].vitorias += vitorias;
		return;
	}

	if (total >= capacidade)
	{
		cresceVetor(ranking, capacidade, total);
	}
	ranking[total].nome = nome;
	ranking[total].vitorias = vitorias;
	total++;
}

void ordenaRanking(RankingJogador *ranking, int total)
{
	for (int i = 0; i < total - 1; i++)
	{
		int melhor = i;
		for (int j = i + 1; j < total; j++)
		{
			if (ranking[j].vitorias > ranking[melhor].vitorias ||
				(ranking[j].vitorias == ranking[melhor].vitorias &&
				 ranking[j].nome < ranking[melhor].nome))
			{
				melhor = j;
			}
		}

		if (melhor != i)
		{
			RankingJogador temporario = ranking[i];
			ranking[i] = ranking[melhor];
			ranking[melhor] = temporario;
		}
	}
}

void menuRanking()
{
	const string RESET = "\033[0m";
	const string CIANO = "\033[1;36m";
	const string AMARELO = "\033[1;33m";
	const string VERMELHO = "\033[1;31m";
	const string VERDE = "\033[1;32m";
	const string CINZA = "\033[90m";

	int totalHistorico = 0;
	int invalidos = 0;
	bool arquivoExiste = false;
	string erro;
	RegistroHistorico *historico = carregaHistorico(totalHistorico, invalidos, arquivoExiste, erro);

	system("cls");
	cout << CIANO << "\n╔════════════════════════════════════════════════════╗\n";
	cout << "║                                                    ║\n";
	cout << "║" << AMARELO << "              R A N K I N G  G E R A L             " << CIANO << " ║\n";
	cout << "║                                                    ║\n";
	cout << "╠════════════════════════════════════════════════════╣\n";

	if (!erro.empty())
	{
		cout << "║ " << VERMELHO << "Nao foi possivel carregar o historico." << RESET << CIANO
			 << "              ║\n";
		cout << "╚════════════════════════════════════════════════════╝" << RESET << endl;
		cout << VERMELHO << erro << RESET << endl;
		delete[] historico;
		aguardaEnter();
		return;
	}

	if (!arquivoExiste)
	{
		cout << "║ " << CINZA << "Nenhuma partida jogada." << RESET << CIANO
			 << "                         ║\n";
		cout << "╚════════════════════════════════════════════════════╝" << RESET << endl;
		aguardaEnter();
		return;
	}

	if (totalHistorico == 0)
	{
		cout << "║ " << CINZA << "Nenhuma partida valida registrada." << RESET << CIANO
			 << "               ║\n";
		if (invalidos > 0)
		{
			cout << "║ " << CINZA << invalidos << " registro(s) invalido(s) ignorado(s)." << RESET << CIANO
				 << "       ║\n";
		}
		cout << "╚════════════════════════════════════════════════════╝" << RESET << endl;
		delete[] historico;
		aguardaEnter();
		return;
	}

	RankingJogador *ranking = nullptr;
	int totalRanking = 0;
	int capacidadeRanking = 0;

	for (int i = 0; i < totalHistorico; i++)
	{
		adicionaVitoriaRanking(ranking, totalRanking, capacidadeRanking, historico[i].nome1, historico[i].vitorias1);
		adicionaVitoriaRanking(ranking, totalRanking, capacidadeRanking, historico[i].nome2, historico[i].vitorias2);
	}
	ordenaRanking(ranking, totalRanking);

	cout << "║ " << AMARELO << left << setw(6) << "POS" << setw(34) << "JOGADOR"
		 << right << setw(10) << "VITORIAS" << RESET << CIANO << " ║\n";
	cout << "╠════════════════════════════════════════════════════╣\n";

	for (int i = 0; i < totalRanking; i++)
	{
		const string *cor = &VERDE;
		if (i == 0)
		{
			cor = &AMARELO;
		}
		else if (i == 1)
		{
			cor = &CINZA;
		}

		cout << "║ " << *cor << left << setw(6) << (to_string(i + 1) + ".")
			 << setw(34) << ranking[i].nome
			 << right << setw(10) << ranking[i].vitorias
			 << RESET << CIANO << " ║\n";
	}

	if (invalidos > 0)
	{
		cout << "╠════════════════════════════════════════════════════╣\n";
		cout << "║ " << CINZA << invalidos << " registro(s) invalido(s) ignorado(s)." << RESET << CIANO
			 << "       ║\n";
	}
	cout << "╚════════════════════════════════════════════════════╝" << RESET << endl;

	delete[] ranking;
	delete[] historico;
	aguardaEnter();
}

void menuComoJogar()
{
	cout << "\nComo jogar" << endl;
	cout << "Dois jogadores disputam a arena usando bombas para atingir o adversario." << endl;
	cout << "Jogador 1: W, A, S, D para mover e F para colocar bomba." << endl;
	cout << "Jogador 2: setas para mover e Enter para colocar bomba." << endl;
	cout << "P pausa ou continua a partida. ESC permite confirmar o abandono." << endl;
	cout << "Vence a partida quem ganhar duas rodadas." << endl;
	aguardaEnter();
}

void menuSobre()
{
	cout << "\nBomberman" << endl;
	cout << "Universidade do Vale do Itajai" << endl;
	cout << "Curso de Ciencia da Computacao" << endl;
	cout << "Algoritmos e Programacao II (22817)" << endl;
	cout << "Equipe: Luiz Eduardo Franke e Pedro Henrique Nicolini." << endl;
	cout << "Professor: Thiago Felsky." << endl;
	cout << "Novembro/2026" << endl;
	aguardaEnter();
}

bool leInteiro(const string &mensagem, int &valor)
{
	while (true)
	{
		cout << mensagem;
		string linha;
		if (!getline(cin, linha))
		{
			return false;
		}

		istringstream entrada(linha);
		char extra;
		if ((entrada >> valor) && !(entrada >> extra))
		{
			return true;
		}
		cout << "Digite um numero inteiro valido." << endl;
	}
}

bool leNomeJogador(const string &mensagem, string &nome)
{
	while (true)
	{
		cout << mensagem;
		if (!getline(cin, nome))
		{
			return false;
		}

		bool valido = !nome.empty() && nome.size() <= 10;
		for (size_t i = 0; i < nome.size(); i++)
		{
			if (nome[i] == ',' || isspace(static_cast<unsigned char>(nome[i])))
			{
				valido = false;
				break;
			}
		}
		if (valido)
		{
			return true;
		}
		cout << "O nome deve ter de 1 a 10 caracteres, sem espacos ou virgulas." << endl;
	}
}

void limpaBufferEntrada()
{
	HANDLE entrada = GetStdHandle(STD_INPUT_HANDLE);
	if (entrada == INVALID_HANDLE_VALUE || entrada == nullptr || !FlushConsoleInputBuffer(entrada))
	{
		cerr << "Aviso: nao foi possivel limpar o buffer de entrada do console." << endl;
	}
	cin.clear();
}

void aguardaEnter()
{
	cout << "\nPressione Enter para continuar...";
	string linha;
	getline(cin, linha);
}

// ===================== MAIN ========================

int main()
{
	SetConsoleOutputCP(CP_UTF8);
	HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD consoleMode;
	if (GetConsoleMode(out, &consoleMode))
	{
		SetConsoleMode(out, consoleMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	}

	// Oculta o cursor piscante do terminal
	CONSOLE_CURSOR_INFO cursor;
	GetConsoleCursorInfo(out, &cursor);
	cursor.bVisible = FALSE;
	SetConsoleCursorInfo(out, &cursor);

	srand(static_cast<unsigned int>(time(nullptr)));
	int opcao;
	do
	{
		opcao = exibeMenu();
		switch (opcao)
		{
		case 1:
			menuJogar();
			break;
		case 2:
			menuHistorico();
			break;
		case 3:
			menuComoJogar();
			break;
		case 4:
			menuSobre();
			break;
		case 5:
			menuRanking();
			break;
		case 6:
			cout << "\nSaindo do Bomberman..." << endl;
			break;
		}
	} while (opcao != 6);

	return 0;
}
