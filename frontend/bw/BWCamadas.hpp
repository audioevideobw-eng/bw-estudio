/******************************************************************************
    BW Estúdio ao vivo: nome e cargo, logo e cronômetro por cima do programa.
    Criado em 26/12/2026; refeito em 28/12/2026 (aparência livre, arrastar e
    Aplicar) pela BW Audiovisual. GPL v2 ou posterior, como o resto.

    Cada peça tem duas aparências: a que está no ar e a do rascunho. Mexer com
    a peça no ar muda só o rascunho, até o operador tocar em Aplicar.
    Quem põe e tira do ar (canal, entrada, saída, tempo) é o BWOverlay.
******************************************************************************/
#pragma once

#include "BWEstilo.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QImage>
#include <QList>
#include <QObject>
#include <QString>

class QTimer;

class BWCamadas : public QObject {
	Q_OBJECT

public:
	struct Pessoa {
		QString nome;
		QString cargo;
	};

	static BWCamadas *Instalar(QObject *dono);
	static BWCamadas *Motor();

	/* a aparência; p = BWEstilo::Nome, Logo ou Crono */
	const BWEstilo &Estilo(int p) const { return rascunho[p]; }
	void DefinirEstilo(int p, const BWEstilo &estilo);
	bool NoAr(int p) const;
	bool Pendente(int p) const;
	void Aplicar(int p);
	void Descartar(int p);
	/* a imagem do rascunho, para a telinha */
	OBSSource ComoVaiFicar(int p);

	/* nome e cargo */
	QList<Pessoa> Pessoas() const { return pessoas; }
	int Atual() const { return atual; }
	void Adicionar(const QString &nome, const QString &cargo);
	void Corrigir(int indice, const QString &nome, const QString &cargo);
	void Tirar(int indice);
	void Escolher(int indice);
	bool NomeNoAr() const { return NoAr(BWEstilo::Nome); }
	bool PorNome(bool sim);
	/* soma a lista colada de planilha */
	int TrazerLista(const QString &texto);

	QString Logo() const { return logo; }
	bool TemLogo() const { return !imagemDoLogo.isNull(); }
	void DefinirLogo(const QString &arquivo);
	bool LogoNoAr() const { return NoAr(BWEstilo::Logo); }
	bool PorLogo(bool sim);

	/* cronômetro regressivo */
	int Minutos() const { return minutos; }
	void DefinirMinutos(int quantos);
	bool Contando() const { return contando; }
	void Comecar();
	void Parar();
	void Zerar();
	QString Relogio() const;
	bool CronoNoAr() const { return NoAr(BWEstilo::Crono); }
	bool PorCrono(bool sim);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWCamadas(QObject *dono);
	~BWCamadas();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void Guardar(obs_data_t *dados, bool salvando, void *eu);
	void Montar(int p);
	void Desmontar();
	void Pintar(int p);
	void PintarTudo();
	bool Por(int p, bool sim);
	void LerLogo();
	void AcertarCaixaDoLogo();
	qint64 RestamMs() const;

	OBSSource viva[BWEstilo::TotalDePecas], ensaio[BWEstilo::TotalDePecas];
	BWEstilo noAr[BWEstilo::TotalDePecas], rascunho[BWEstilo::TotalDePecas];

	QList<Pessoa> pessoas;
	int atual = -1;

	QString logo;
	QImage imagemDoLogo;

	int minutos = 5;
	bool contando = false;
	qint64 restavam = 5 * 60 * 1000; /* quanto faltava quando começou ou parou */
	qint64 comecou = 0;              /* relógio do computador no instante em que começou */
	QString escrito;
	QTimer *relogio = nullptr;
};
