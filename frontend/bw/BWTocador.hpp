#pragma once

/* D2 (CONFERENCIA 27/12 00h10): controle da mídia na mesa. Desenho: docs/estudio-bw/desenho/BarraMidia.html.
 *
 * Motor (BWTocador) e a barra de 44 que fica embaixo da imagem da PRÉVIA e do NO AR (BWBarraMidia).
 *
 * Regras:
 *  - Desde 27/12 14h52 (dono) os controles ficam só na PRÉVIA; a barra do NO AR só mostra o tempo.
 *  - NO AR: tocar e pausar, voltar ao início, ir a um ponto, Repetir. Pausar segura o quadro e cala o som sem estalo
 *    (o som desce em 10 ms antes de a mídia parar: filtro "bw_rampa", só nosso).
 *  - PRÉVIA: as mesmas ações, sem ir ao ar nem para a gravação (fonte que não está no ar não entra na mistura).
 *    Parar num ponto MARCA de onde a mídia entra ("Entra a partir de 0:35"); voltar ao início apaga a marca.
 *    A marca vale para a próxima entrada no ar e depois some (a entrada seguinte é do começo).
 *  - A marca fica guardada na fonte da mesa (ajuste privado "bw_entra_ms"); Repetir é o ajuste "looping" da mídia.
 *  - Nada aqui mexe no leitor de mídia do OBS: só usa as ações de mídia que ele já oferece. */

#include <obs.hpp>

#include <QString>
#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;
class BWTrilhoDaMidia;
class BWIconeDaMidia;

namespace BWTocador {

struct Estado {
	bool midia = false; /* a fonte da mesa é um vídeo ou um som em arquivo */
	bool noAr = false;  /* a mídia está no ar agora (programa, PIP, overlay) */
	bool tocando = false;
	bool pausada = false;
	bool acabou = false;
	bool repete = false;
	qint64 posMs = 0;
	qint64 durMs = 0;
	qint64 entraMs = 0; /* marca da prévia; 0 = entra do começo */
	bool janela = false; /* é a mídia de outro programa, mostrada numa fonte de janela (BWSessao) */
	bool lista = false; /* é a fonte "Vídeos": quem manda no Repetir e no começo é a regra da lista */
};

Estado Ler(obs_source_t *cena); /* vale também para a fonte "Vídeos" (a lista) */
QString Relogio(qint64 ms); /* 0:35, 12:07, 1:02:03 */

void TocarPausar(obs_source_t *cena);
void IrPara(obs_source_t *cena, qint64 ms);
void Inicio(obs_source_t *cena);
void Repetir(obs_source_t *cena, bool repetir);

/* Chamar logo antes de pôr a cena no ar (CORTAR, FUSÃO, MOVER, Corte direto, overlay). Faz o D1 (mídia que já está
 * no ar recomeça) e a marca da prévia (entra do ponto marcado). */
void AntesDeEntrar(obs_source_t *cena, qint64 marcaDoEnsaio = 0);

/* Pedido do dono (27/12, 14h52): com o vídeo NO AR, a PRÉVIA tem de tocar, pausar e marcar o começo do mesmo vídeo sem
 * mexer no ar. O ensaio é uma cópia particular da cena, com a sua própria mídia, muda e fora de toda saída. As funções
 * daqui de cima valem nela como em qualquer cena. Serve também para o Ajustar imagem. */
OBSScene CriarEnsaio(obs_source_t *cena, bool repetir = false);
/* tudo o que, mudando, obriga a refazer a cópia (arquivo, corte, recorte de fundo, cor) */
QString AssinaturaDoEnsaio(obs_source_t *cena);

void Registrar(); /* o filtro da rampa de som; chamar uma vez, com o programa já de pé */

} // namespace BWTocador

/* A barra de 44 embaixo da imagem. Não guarda estado: a mesa manda o estado a cada volta do relógio. */
class BWBarraMidia : public QWidget {
public:
	/* doAr: a mídia é a que está no ar. comanda: tem botões (a do quadro NO AR só mostra o tempo). */
	BWBarraMidia(bool doAr, QWidget *parent = nullptr, bool comanda = true);

	void Mostrar(const BWTocador::Estado &estado, bool jaNoAr);

	std::function<void()> aoInicio;
	std::function<void()> aoTocar;
	std::function<void(bool)> aoRepetir;
	std::function<void(double)> aoIr; /* 0 a 1 da duração */

private:
	bool doAr;
	bool comanda;
	BWIconeDaMidia *inicio = nullptr;
	BWIconeDaMidia *tocar = nullptr;
	BWTrilhoDaMidia *trilho = nullptr;
	QLabel *tempo = nullptr;
	QPushButton *repetir = nullptr;
	QLabel *recado = nullptr;
	QString ultimoTexto;
};

/* Linha fina de progresso do quadro da fonte (4 de altura; some quando a fonte não é mídia) */
class BWLinhaDaMidia : public QWidget {
public:
	explicit BWLinhaDaMidia(QWidget *parent = nullptr);
	void Definir(double parte); /* 0 a 1; negativo esconde a linha (o lugar continua) */

protected:
	void paintEvent(QPaintEvent *evento) override;

private:
	double parte = -1.0;
};
