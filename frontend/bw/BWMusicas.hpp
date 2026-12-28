/******************************************************************************
    BW Estúdio ao vivo: a lista de áudio (pedido do dono, 28/12 16h51).
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    As músicas do intervalo, como na mesa de um DJ: uma lista que toca sozinha,
    com uma música entrando enquanto a outra sai. Cortar câmeras não mexe nela.
    Para o resto do programa é uma fonte só, "Músicas": volume em Som, destino em
    Rotas de áudio. A lista fica salva com o evento.
******************************************************************************/
#pragma once

#include "BWVozes.hpp"

#include <obs-frontend-api.h>

#include <QObject>
#include <QStringList>

class QTimer;

class BWMusicas : public QObject {
	Q_OBJECT

public:
	static BWMusicas *Instalar(QObject *dono);
	static BWMusicas *Motor();

	const QStringList &Lista() const { return lista; }
	int Atual() const { return atual; }
	/* a que entra depois (com embaralhar, já sorteada); -1 se não há */
	int Seguinte() const { return seguinte; }
	bool Tocando() const { return bool(voz) && !pausada; }
	bool Pausada() const { return bool(voz) && pausada; }
	qint64 PosicaoMs() const;
	qint64 DuracaoMs() const;
	OBSSource Fonte() const { return vozes.Fonte(); }

	void Adicionar(const QStringList &arquivos);
	void Tirar(int indice);
	void MoverPara(int de, int para);
	void Tocar(int indice);
	void TocarPausar();
	void Proxima();
	void Anterior(); /* passados 3 s, volta ao começo desta; antes disso, vai para a de trás */
	void IrPara(qint64 ms);
	void BaixarEParar(); /* desce em 3 s e para */
	/* a música fica baixinha para alguém falar, e volta no segundo toque */
	void Baixar(bool sim);
	bool Baixa() const { return baixa; }

	bool Repetir() const { return repetir; }
	void DefinirRepetir(bool sim);
	bool Embaralhar() const { return embaralhar; }
	void DefinirEmbaralhar(bool sim);
	int FusaoMs() const { return fusaoMs; }
	void DefinirFusao(int ms);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWMusicas(QObject *dono);
	~BWMusicas();
	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool salvando, void *ponteiro);
	void Volta();
	void Por(int indice, int trocaMs);
	void Parar();
	void Sortear();
	float Volume() const { return baixa ? 0.18f : 1.0f; }

	BWVozes vozes;
	BWVozes::Voz voz;
	QStringList lista;
	QStringList tocadas; /* embaralhar: ninguém repete antes de todas tocarem */
	int atual = -1, seguinte = -1;
	bool pausada = false, baixa = false, repetir = true, embaralhar = false;
	int fusaoMs = 3000;
	int faltaram = 0;
	QTimer *relogio = nullptr;
};
