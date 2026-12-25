# BW Estúdio ao vivo (25/12/2026): troca o nome do OBS pelo desta edição nos textos instalados.
# Mexe só no VALOR de cada linha Chave="valor" dos arquivos data\**\locale\*.ini. Chaves "BW.*" ficam como estão
# (é nelas que mora o crédito ao OBS Studio da janela Sobre). Nomes de outros produtos não são trocados.
param([Parameter(Mandatory = $true)][string]$Raiz)
$ErrorActionPreference = 'Stop'
$nome = "BW Est$([char]0xFA)dio"
$utf8 = New-Object System.Text.UTF8Encoding($false)
$linha = [regex]'(?m)^(?<chave>[^=#\r\n][^=\r\n]*)=(?<valor>[^\r\n]*)'
$sozinho = [regex]'(?<![A-Za-z0-9])(?<!Streamlabs )OBS(?![A-Za-z0-9])(?! Classic)'
$link = [regex]'<a href=\\?[''"]https?://(?:www\.)?obsproject\.com[^''"\\]*\\?[''"]>(?<texto>.*?)</a>'
$arquivos = 0; $trocas = 0; $sobras = New-Object System.Collections.Generic.List[string]
$pasta = Join-Path $Raiz 'data'
if (-not (Test-Path $pasta)) { throw "BW: pasta data nao encontrada em $Raiz" }
Get-ChildItem $pasta -Recurse -Filter *.ini | Where-Object { $_.Directory.Name -eq 'locale' } | ForEach-Object {
    $arq = $_
    $texto = [System.IO.File]::ReadAllText($arq.FullName, $utf8)
    $cont = @{ n = 0 }
    [System.Text.RegularExpressions.MatchEvaluator]$avaliar = {
        param($m)
        $chave = $m.Groups['chave'].Value
        $valor = $m.Groups['valor'].Value
        if ($chave.StartsWith('BW.')) { return $m.Value }
        $v = $link.Replace($valor, '${texto}')
        $v = $v.Replace('OBS Studio', $nome)
        $v = $sozinho.Replace($v, $nome)
        if ($v -cne $valor) { $cont.n++ }
        if (($v -cmatch '(?<![A-Za-z0-9])OBS(?![A-Za-z0-9])|obsproject') -and ($arq.Name -in 'en-US.ini', 'pt-BR.ini')) {
            $sobras.Add("$($arq.Directory.Parent.Name)/$($arq.Name): $chave=$v")
        }
        return "$chave=$v"
    }
    $novo = $linha.Replace($texto, $avaliar)
    $n = $cont.n
    if ($n -gt 0) {
        [System.IO.File]::WriteAllText($arq.FullName, $novo, $utf8)
        $arquivos++; $trocas += $n
    }
}
Write-Host "BW: nome trocado em $trocas linhas de $arquivos arquivos de texto."
Write-Host "BW: linhas em en-US e pt-BR que ainda citam o OBS (de proposito: outros produtos): $($sobras.Count)"
$sobras | ForEach-Object { Write-Host "  $_" }
if ($trocas -eq 0) { throw 'BW: nenhuma linha trocada; os arquivos de texto mudaram de lugar?' }
