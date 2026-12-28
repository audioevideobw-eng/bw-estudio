/******************************************************************************
    BW Estúdio ao vivo: janela de escolher arquivo (ver BWArquivos.hpp).
******************************************************************************/
#include "BWArquivos.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QApplication>
#include <QFileInfo>
#include <QHash>
#include <QTranslator>

namespace {
class Tradutor : public QTranslator {
public:
	using QTranslator::QTranslator;
	bool isEmpty() const override { return false; }
	QString translate(const char *contexto, const char *texto, const char *, int) const override
	{
		static const QHash<QByteArray, const char *> pt = {
			{"Look in:", "Pasta:"},
			{"File name:", "Nome:"},
			{"File &name:", "&Nome:"},
			{"Files of type:", "Tipo:"},
			{"Save as type:", "Salvar como:"},
			{"Directory:", "Pasta:"},
			{"&Open", "&Abrir"},
			{"Open", "Abrir"},
			{"&Choose", "&Escolher"},
			{"&Save", "&Salvar"},
			{"Save", "Salvar"},
			{"Cancel", "Cancelar"},
			{"Name", "Nome"},
			{"Size", "Tamanho"},
			{"Type", "Tipo"},
			{"Kind", "Tipo"},
			{"Date Modified", "Data"},
			{"My Computer", "Este computador"},
			{"Computer", "Este computador"},
			{"File Folder", "Pasta"},
			{"Folder", "Pasta"},
			{"Drive", "Disco"},
			{"Back", "Voltar"},
			{"Forward", "Avançar"},
			{"Parent Directory", "Pasta de cima"},
			{"Create New Folder", "Nova pasta"},
			{"&New Folder", "&Nova pasta"},
			{"New Folder", "Nova pasta"},
			{"List View", "Lista"},
			{"Detail View", "Detalhes"},
			{"&Rename", "&Renomear"},
			{"&Delete", "E&xcluir"},
			{"Show &hidden files", "Mostrar arquivos &escondidos"},
			{"Recent Places", "Lugares recentes"},
			{"%1 already exists.\nDo you want to replace it?", "%1 já existe.\nQuer substituir?"},
			{"%1\nFile not found.\nPlease verify the correct file name was given.", "%1\nArquivo não encontrado."},
		};
		if (!contexto || !texto || (strcmp(contexto, "QFileDialog") != 0 && strcmp(contexto, "QFileSystemModel") != 0 &&
					    strcmp(contexto, "QAbstractFileIconProvider") != 0)) {
			return QString();
		}
		const auto achado = pt.constFind(QByteArray(texto));
		return achado == pt.constEnd() ? QString() : QString::fromUtf8(achado.value());
	}
};
QByteArray Chave(const char *chave)
{
	return QByteArray("UltimaPasta.") + chave;
}
} // namespace

namespace BWArquivos {
void Instalar()
{
	static bool posto = false;
	if (!posto) {
		posto = true;
		qApp->installTranslator(new Tradutor(qApp));
	}
}

QString UltimaPasta(const char *chave, const QString &deFabrica)
{
	const char *guardada = config_get_string(obs_frontend_get_user_config(), "BWEstudio", Chave(chave).constData());
	const QString pasta = guardada ? QString::fromUtf8(guardada) : QString();
	return !pasta.isEmpty() && QFileInfo(pasta).isDir() ? pasta : deFabrica;
}

void Lembrar(const char *chave, const QString &arquivo)
{
	if (arquivo.isEmpty()) {
		return;
	}
	config_set_string(obs_frontend_get_user_config(), "BWEstudio", Chave(chave).constData(),
			  QFileInfo(arquivo).absolutePath().toUtf8().constData());
	config_save_safe(obs_frontend_get_user_config(), "tmp", nullptr);
}
} // namespace BWArquivos
