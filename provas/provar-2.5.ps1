# Prova da tarefa 2.5: o pacote leva licencas, creditos e o endereco do codigo-fonte, e todo binario tem dono no inventario.
# Uso: powershell -File provar-2.5.ps1 -Bw C:\p\bw -Saida C:\p\saida -Commit <commit do pacote>
param([string]$Bw, [string]$Saida, [string]$Commit)
$ErrorActionPreference = 'Stop'
New-Item $Saida -ItemType Directory -Force | Out-Null
$resumo = Join-Path $Saida 'resumo.txt'
$falhas = New-Object System.Collections.Generic.List[string]
function Diz([string]$t) { Write-Host $t; Add-Content -Path $resumo -Value $t -Encoding UTF8 }
function Confere([string]$nome, [bool]$ok, [string]$detalhe = '') {
    $s = if ($ok) { 'PASSOU' } else { 'FALHOU' }
    Diz ("[{0}] {1} {2}" -f $s, $nome, $detalhe)
    if (-not $ok) { $falhas.Add($nome) }
}
Diz "=== PROVA 2.5 em $(Get-Date -Format u) ==="
Diz "pacote do commit $Commit"

# ---------- 1. o que tem dentro
$todos = Get-ChildItem $Bw -Recurse -File | Sort-Object FullName
$todos | ForEach-Object { "{0}|{1}" -f $_.FullName.Substring($Bw.Length + 1), $_.Length } | Set-Content "$Saida\arquivos.txt" -Encoding UTF8
$bin = @($todos | Where-Object { $_.Extension -in '.dll', '.exe', '.pyd' })
$bin | ForEach-Object { $v = $_.VersionInfo; "{0}|{1}|{2}|{3}|{4}" -f $_.FullName.Substring($Bw.Length + 1), $v.FileVersion, $v.CompanyName, $v.ProductName, $v.LegalCopyright } | Set-Content "$Saida\binarios.txt" -Encoding UTF8
Diz "  $($todos.Count) arquivos; $($bin.Count) binarios (.dll, .exe, .pyd)"

# ---------- 2. licencas e LEIA-ME
Diz "--- 2. licencas, creditos e endereco do codigo"
$lic = Join-Path $Bw 'licencas'
Confere 'existe a pasta licencas na raiz do pacote' (Test-Path $lic)
foreach ($f in 'GPL-2.0.txt', 'GPL-3.0.txt', 'LGPL-3.0.txt', 'Apache-2.0.txt', 'BSL-1.0.txt', 'OFL-1.1-Inter.txt', 'OFL-1.1-Michroma.txt', 'AUTORES-DO-OBS.txt', 'TERCEIROS.md') {
    $p = Join-Path $lic $f
    Confere "licencas\$f" ((Test-Path $p) -and (Get-Item $p).Length -gt 500)
}
$leia = Join-Path $Bw 'LEIA-ME.txt'
Confere 'LEIA-ME.txt na raiz' (Test-Path $leia)
if (Test-Path $leia) {
    $t = Get-Content $leia -Raw -Encoding UTF8
    Confere 'LEIA-ME diz que e versao modificada do OBS Studio 32.2.2, com data' ($t -match 'vers.o modificada do OBS Studio 32\.2\.2' -and $t -match '25/12/2026')
    Confere 'LEIA-ME da o endereco do codigo-fonte' ($t -match 'https://github\.com/audioevideobw-eng/bw-estudio')
    Confere 'LEIA-ME traz o commit exato deste pacote' ($Commit.Length -eq 40 -and $t -match $Commit) "($Commit)"
    Confere 'LEIA-ME diz a licenca e que nao ha garantia' ($t -match 'GNU' -and $t -match 'garantia')
    Confere 'LEIA-ME diz que nao e feito nem apoiado pelo OBS Project' ($t -match 'n.o . feito')
    Confere 'LEIA-ME nao promete o que nao tem (NDI, Zoom)' (-not ($t -match 'NDI|Zoom'))
}
if (Test-Path (Join-Path $lic 'GPL-2.0.txt')) {
    Confere 'GPL-2.0 e o texto da versao 2' ((Get-Content (Join-Path $lic 'GPL-2.0.txt') -Raw) -match 'Version 2, June 1991')
    Confere 'GPL-3.0 e o texto da versao 3' ((Get-Content (Join-Path $lic 'GPL-3.0.txt') -Raw) -match 'Version 3, 29 June 2007')
    Confere 'LGPL-3.0 e o texto da versao 3' ((Get-Content (Join-Path $lic 'LGPL-3.0.txt') -Raw) -match 'GNU LESSER GENERAL PUBLIC LICENSE' )
}

# ---------- 3. todo binario tem dono no inventario
Diz "--- 3. inventario de terceiros"
$inv = Join-Path $lic 'TERCEIROS.md'
$semDono = New-Object System.Collections.Generic.List[string]
if (Test-Path $inv) {
    # cada linha de tabela do inventario tem, na ultima coluna, os padroes de arquivo separados por espaco
    $padroes = New-Object System.Collections.Generic.List[string]
    foreach ($l in Get-Content $inv -Encoding UTF8) {
        if ($l -match '^\|' -and $l -notmatch '^\|\s*-' -and $l -notmatch 'Arquivos no pacote') {
            $col = ($l.Trim('|') -split '\|') | ForEach-Object { $_.Trim() }
            foreach ($p in ($col[-1] -split '\s+')) { if ($p -and $p -ne '-') { $padroes.Add($p.Trim('`')) } }
        }
    }
    Diz "  padroes de arquivo no inventario: $($padroes.Count)"
    foreach ($b in $bin) {
        $rel = $b.FullName.Substring($Bw.Length + 1) -replace '\\', '/'
        $ok = $false
        foreach ($p in $padroes) { if ($rel -like $p -or $b.Name -like $p) { $ok = $true; break } }
        if (-not $ok) { $semDono.Add($rel) }
    }
    $semDono | Set-Content "$Saida\binarios-sem-dono.txt" -Encoding UTF8
    $semDono | Select-Object -First 40 | ForEach-Object { Diz "    sem dono: $_" }
    Confere 'todo binario do pacote tem dono no inventario' ($semDono.Count -eq 0) "($($semDono.Count) de $($bin.Count) sem dono)"
    $usados = 0; foreach ($p in $padroes) { if ($bin | Where-Object { (($_.FullName.Substring($Bw.Length + 1) -replace '\\', '/') -like $p) -or ($_.Name -like $p) } | Select-Object -First 1) { $usados++ } else { Diz "    padrao sem arquivo no pacote: $p" } }
    Diz "  padroes que acharam arquivo: $usados de $($padroes.Count)"
}

# ---------- 4. o que nao pode estar no pacote
Diz "--- 4. o que nao pode estar"
$ruins = @($todos | Where-Object { $_.Name -match '^(obs64\.exe|updater\.exe|Processing\.NDI.*|.*zoom.*sdk.*)$' })
$pdb = @($todos | Where-Object { $_.Extension -eq '.pdb' })
Confere 'sem arquivos de depuracao (.pdb) no pacote do dono' ($pdb.Count -eq 0) "($($pdb.Count))"
Confere 'sem obs64.exe, atualizador, NDI ou kit do Zoom' ($ruins.Count -eq 0) "($(($ruins | ForEach-Object Name) -join ', '))"
$segredo = @($todos | Where-Object { $_.Extension -in '.ini', '.json', '.txt', '.md' -and $_.Length -lt 2MB -and $_.FullName -notmatch '\\locale\\|\\licencas\\' } | Where-Object { (Get-Content $_.FullName -Raw -ErrorAction SilentlyContinue) -match '(?i)(stream_?key|live_[0-9a-z]{20,}|password\s*=\s*\S{6,})' })
Diz "  arquivos de texto com cara de chave ou senha (fora das traducoes e das licencas): $($segredo.Count)"; $segredo | Select-Object -First 10 | ForEach-Object { Diz "    olhar: $($_.FullName.Substring($Bw.Length + 1))" }

Diz "=== FIM: $($falhas.Count) falha(s) ==="
$falhas | ForEach-Object { Diz "  falhou: $_" }
exit 0
