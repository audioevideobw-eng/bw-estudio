#pragma once

/* D7 (CONFERENCIA 27/12 00h16 e 01h50): qual som o REC grava.
 *
 * A trilha do gravador é sempre a mesma (a mistura Gravação). A escolha muda QUEM entra nela, com a rampa que as rotas
 * já têm; por isso dá para trocar gravando, sem parar o arquivo e sem estalo.
 *   Mistura própria: as chaves de Gravação de cada fonte, como o operador deixou (é o jeito de antes).
 *   Master:          entra na Gravação quem está na Transmissão, e a Gravação passa a seguir o volume do MASTER.
 *   Switcher:        só o som que vem junto com o vídeo, pela placa de captura (uma fonte, ou todas as placas).
 *   Interface:       só a entrada da interface de áudio (uma fonte, ou todas as entradas).
 * "Faixas separadas" não está aqui: precisa de duas misturas a mais e as seis estão ocupadas (ver o diário de 27/12).
 * Trocar o som do REC não mexe na Transmissão, no Master nem nas saídas. Guardado com o evento, em modules/bw_rec. */

#include <obs.hpp>

#include <QString>

#include <string>
#include <vector>

namespace BWRecSom {

enum Tipo { Propria = 0, Master = 1, Switcher = 2, Interface = 3 };

struct Escolha {
	Tipo tipo = Propria;
	std::string uuid; /* a fonte, em Switcher e Interface; vazio = todas daquele tipo */
	bool operator==(const Escolha &o) const { return tipo == o.tipo && uuid == o.uuid; }
};

struct Opcao {
	Escolha escolha;
	QString titulo;
	QString explicacao;
};

void Instalar(); /* uma vez, com as rotas de pé */
Escolha Atual();
std::vector<Opcao> Opcoes();
QString Titulo(const Escolha &escolha);
void Escolher(const Escolha &escolha);
/* a Gravação está seguindo o Master? (o MASTER pergunta) */
bool SegueOMaster();

} // namespace BWRecSom
