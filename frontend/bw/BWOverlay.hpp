/******************************************************************************
    BW Estúdio ao vivo: os oito números que entram por cima do que está no ar.
    Refeito em 28/12/2026 (pedido do dono): os números nascem VAZIOS e cada um
    recebe o que o operador quiser: uma fonte da mesa, o nome, o logo, o
    cronômetro ou o PIP, com entrada, saída e tempo no ar próprios.
    GPL v2 ou posterior, como o resto.

    Canais de saída: 0 programa · 17 cronômetro, 18 logo, 19 nome e 20 PIP
    quando estão no ar sem número · 21 a 28 os números · 30 vinheta · 31 preta.
    Número maior fica por cima.
******************************************************************************/
#pragma once

#include "BWPorta.hpp"

#include <obs.hpp>

#include <QObject>
#include <QRectF>
#include <QString>

#include <functional>
#include <vector>

/* só para avisar quem mostra os números */
class BWOverlaySinais : public QObject {
	Q_OBJECT

public:
	using QObject::QObject;

signals:
	void Mudou();
};

namespace BWOverlay {
const int PRIMEIRO_LIVRE = 1;
const int ULTIMO = 8;

enum Tipo { Vazio = 0, Fonte, Nome, Logo, Crono, Pip, TotalDeTipos };

struct Casa {
	int tipo = Vazio;
	QString uuid, nome; /* só para Fonte */
	BWEntrada entra{BWEntrada::Corte, BWEntrada::Baixo, 300}, sai{BWEntrada::Corte, BWEntrada::Baixo, 300};
	int segundos = 0; /* 0 = fica até tirar */
};

void Instalar(QObject *dono);
BWOverlaySinais *Sinais();

/* nome, logo, cronômetro e PIP dizem aqui qual é a imagem deles, onde ela fica e o que falta para entrar ("" = nada) */
struct Peca {
	std::function<OBSSource()> imagem;
	std::function<QRectF()> onde;
	std::function<void(bool noAr)> aoMudar; /* chamada antes de entrar e depois de sair de vez */
};
void Registrar(int tipo, const Peca &peca);
bool PecaNoAr(int tipo);
bool PorPeca(int tipo, bool sim);
/* em que número a peça está (0 = nenhum) */
int NumeroDaPeca(int tipo);

Casa LerCasa(int numero);
/* a entrada, a saída e o tempo de uma peça valem com ou sem número */
Casa LerPeca(int tipo);
void AcertarPeca(int tipo, const BWEntrada &entra, const BWEntrada &sai, int segundos);
void Acertar(int numero, const BWEntrada &entra, const BWEntrada &sai, int segundos);
/* troca o que está no número; recusa, com o motivo, se ele (ou a peça, em outro número) está no ar */
bool PorNaCasa(int numero, int tipo, obs_source_t *fonte = nullptr, QString *porque = nullptr);
/* arrasta na ordem: quem está entre os dois anda uma casa */
bool Mover(int de, int para, QString *porque = nullptr);
/* esvazia tudo o que não está no ar; devolve quantos ficaram por estarem no ar */
int Zerar();
bool PodeDesfazer();
void Desfazer();

QString NomeDoTipo(int tipo);
QString NomeDaCasa(int numero);
bool Ocupada(int numero);
OBSSource ImagemDa(int numero);
QRectF OndeFica(int numero);

/* 0 = a fonte não tem número */
int NumeroDa(obs_source_t *fonte);
OBSSource FonteDo(int numero);
bool NoAr(int numero);

/* Dá (ou tira, com 0) o número de uma fonte. Recusa, com o motivo em "porque", se o número ou a fonte estão no ar. */
bool Definir(obs_source_t *fonte, int numero, QString *porque = nullptr);
/* Põe no ar ou tira. Devolve o estado novo; "porque" explica quando não fez nada. */
bool Alternar(int numero, QString *porque = nullptr);
/* na hora, sem animação */
void TirarTodos();
/* com a saída de cada um */
void TirarTudoDoAr();
} // namespace BWOverlay
