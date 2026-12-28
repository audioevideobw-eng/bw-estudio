/******************************************************************************
    BW Estúdio ao vivo: a janela de escolher arquivo em português, abrindo onde o operador parou.
    Criado em 28/12/2026 pela BW Audiovisual. GPL v2 ou posterior, como o resto.
    A janela do Windows travaria a mesa enquanto está aberta; por isso usamos a do próprio programa.
******************************************************************************/
#pragma once
#include <QString>

namespace BWArquivos {
void Instalar();                                                     /* põe a janela de arquivos em português */
QString UltimaPasta(const char *chave, const QString &deFabrica);    /* a pasta da última escolha, se ainda existe */
void Lembrar(const char *chave, const QString &arquivo);
} // namespace BWArquivos
