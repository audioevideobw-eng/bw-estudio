/* BW Estúdio ao vivo: mídia na mesa (3.12b).
 * Vídeo, imagem e áudio soltos do Windows viram fonte NOVA da mesa; a capa do vídeo parado é tirada
 * fora da linha da tela e guardada; remover, desfazer, duplicar e trocar o arquivo de uma fonte. */
#pragma once

#include <obs.hpp>

#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>
#include <QWidget>

class QThreadPool;

namespace BWMidia {

enum Tipo { Nenhum = 0, Video = 1, Imagem = 2, Audio = 3 };

/* pelo final do nome do arquivo; Nenhum = formato que a mesa não aceita */
Tipo TipoDoArquivo(const QString &caminho);
QString NomeDoTipo(Tipo tipo);
QString Tempo(qint64 ms);

struct DaCena {
	Tipo tipo = Nenhum;
	QString caminho;
	OBSSource entrada;
	/* a cena foi criada pela mesa (Adicionar fonte ou arquivo solto): a entrada é só dela */
	bool daMesa = false;
};
/* a fonte da mesa é um arquivo de mídia? (cena com uma entrada só, de vídeo, áudio ou imagem em arquivo) */
DaCena Ler(obs_source_t *cena);

/* D1 (27/12): CORTAR, FUSÃO ou MOVER para um vídeo sempre toca do começo. A fonte de mídia só recomeça sozinha quando
 * passa de fora do ar para o ar; se ela JÁ está no ar (tocando ou acabada), é preciso pedir. Chamar logo antes de pôr a
 * cena no ar. Só mexe em mídia da mesa (cena de um arquivo só, vídeo ou som) que já esteja no ar; devolve true se pediu. */
bool TocarDoComeco(obs_source_t *cena);

/* cria uma fonte NOVA da mesa com o arquivo. Nunca mexe em cena que já existe, nunca põe nada no ar. */
OBSSource Criar(const QString &caminho, QString *erro);
OBSSource Duplicar(obs_source_t *cena, QString *erro);
/* guarda tudo o que é preciso para devolver a fonte depois de removida */
OBSData Guardar(obs_source_t *cena);
/* tira a fonte da mesa. O arquivo no disco NÃO é tocado. */
void Remover(obs_source_t *cena);
OBSSource Devolver(obs_data_t *guardado);
bool TrocarArquivo(obs_source_t *cena, const QString &novo);
bool Repete(obs_source_t *cena);
void DefinirRepetir(obs_source_t *cena, bool repetir);

} // namespace BWMidia

/* Capas: um quadro do próprio vídeo (perto de 10% da duração; se for escuro, tenta outro ponto).
 * Tudo o que abre arquivo roda numa linha própria, de prioridade baixa; a tela só recebe o resultado.
 * O resultado fica na memória e no disco: o mesmo arquivo não é aberto de novo a cada desenho nem a cada abertura. */
class BWCapas : public QObject {
	Q_OBJECT

public:
	struct Capa {
		bool pronta = false;
		bool existe = true;
		QImage imagem;
		qint64 duracaoMs = 0;
	};

	static BWCapas *Motor();
	/* devolve o que já se sabe (pode ser "ainda não pronta") e, se preciso, pede o trabalho. Só na linha da tela. */
	Capa Pedir(const QString &caminho, BWMidia::Tipo tipo);
	int Abertos() const { return abertos; }

signals:
	void Pronta(const QString &caminho);

private:
	explicit BWCapas(QObject *dono);

	struct Guardada {
		Capa capa;
		qint64 conferidaEm = 0;
		qint64 tamanho = -1;
		qint64 mudadoEm = -1;
		bool trabalhando = false;
	};
	void Trabalhar(const QString &caminho, BWMidia::Tipo tipo, qint64 tamanhoSabido, qint64 mudadoSabido);

	QHash<QString, Guardada> guardadas;
	QThreadPool *linha = nullptr;
	/* quantas vezes um arquivo de mídia foi aberto para tirar capa (para a prova: não pode crescer sozinho) */
	int abertos = 0;
};

/* O que aparece no quadro quando a mídia está parada: a capa, a duração e o desenho do tipo. */
class BWCapa : public QWidget {
public:
	explicit BWCapa(QWidget *parent = nullptr);
	void Definir(BWMidia::Tipo tipo, const BWCapas::Capa &capa, const QString &nomeDoArquivo);

protected:
	void paintEvent(QPaintEvent *evento) override;

private:
	BWMidia::Tipo tipo = BWMidia::Nenhum;
	BWCapas::Capa capa;
	QString arquivo;
};
