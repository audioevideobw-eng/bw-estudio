/******************************************************************************
    BW Estúdio ao vivo: ajustes da gravação (B4). Criado em 27/12/2026 pela BW
    Audiovisual. GPL v2 ou posterior, como o resto.

    Escreve os ajustes de gravação que o programa já tem (perfil, saída avançada)
    a partir de uma receita curta. Mostra só o que ESTE computador faz: a lista de
    codificadores é a que o programa registrou depois de testar a placa.
    A cópia em outro disco é uma segunda saída com os MESMOS codificadores: não
    codifica duas vezes, e se um disco falha o outro arquivo continua.
******************************************************************************/
#pragma once

#include <obs.hpp>

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <vector>

struct BWReceita {
	enum Qualidade { MuitoAlta = 0, Alta = 1, Boa = 2, PelaTaxa = 3 };
	QString recipiente = "mp4"; /* mov, mp4, mkv */
	QString video;              /* codificador do programa; vazio = o melhor daqui */
	int altura = 0;             /* 0 = igual ao programa */
	QString quadros = "30";
	int bits = 8;
	int qualidade = Alta;
	int taxaMbps = 30;
	QString som = "aac"; /* aac, pcm_s24le, pcm_f32le, pcm_s16le, flac, alac, opus */
	int somKbps = 320;
	int dividirMin = 0;
	int dividirMB = 0;
	bool comTransmissao = false; /* segunda trilha: o som da Transmissão */

	QJsonObject Json() const;
	static BWReceita De(const QJsonObject &json);
	bool operator==(const BWReceita &o) const { return Json() == o.Json(); }
};

class BWRec : public QObject {
	Q_OBJECT

public:
	struct Codificador {
		QString id;
		QString codec;
		QString nome;
		QString familia; /* nvidia, amd, intel, x264, svt */
		bool dezBits = false;
		int ordem = 0;
	};
	enum Pronta { MaiorQualidade = 0, Media = 1, Leve = 2, DoMeuJeito = 3 };

	static BWRec *Instalar(QObject *dono);
	static BWRec *Motor();

	static std::vector<Codificador> Codificadores();
	static Codificador Qual(const QString &id);
	/* também para o MULT REC: os mesmos ajustes, por placa */
	static OBSData AjustesDoCodificador(const BWReceita &r, const Codificador &c);
	static BWReceita Receita(Pronta qual);
	/* a combinação existe? senão, por quê */
	static bool Combina(const BWReceita &r, QString *motivo = nullptr);

	BWReceita Atual() const;
	/* grava os ajustes no perfil. Não mexe em nada com gravação ou transmissão rodando. */
	bool Aplicar(const BWReceita &r, QString &erro);
	static bool Ocupado();
	bool TemReceita() const; /* falso = ainda no ajuste que veio com o programa */

	QString Pasta() const;
	bool DefinirPasta(const QString &pasta, QString &erro);
	QString PastaDaCopia() const; /* vazia = sem cópia */
	bool DefinirPastaDaCopia(const QString &pasta, QString &erro);
	QString Nome() const;
	void DefinirNome(const QString &nome);

	/* megabits por segundo: medido na última gravação com esta receita ou, sem medida, estimado */
	double Taxa(const BWReceita &r, bool *medida = nullptr) const;

	struct Agora {
		bool gravando = false;
		qint64 ms = 0;
		qint64 bytes = 0;
		bool copiando = false;
	};
	Agora Ler() const;

	QJsonObject Guardadas() const;
	void Guardar(const QString &nome, const BWReceita &r);
	void Apagar(const QString &nome);

signals:
	void Mudou();
	void Aviso(const QString &texto);

private:
	explicit BWRec(QObject *dono);
	~BWRec();

	static void Evento(enum obs_frontend_event evento, void *dados);
	static void CopiaParou(void *dados, calldata_t *chamada);
	void ComecarCopia();
	void PararCopia();
	void Medir();
	static double Som(const BWReceita &r);

	QString Chave(const BWReceita &r) const;

	OBSOutputAutoRelease copia;
	bool parandoCopia = false;
};
