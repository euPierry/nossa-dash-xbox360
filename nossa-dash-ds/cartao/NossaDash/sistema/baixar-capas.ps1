# Baixa as capas, os fundos e os prints dos jogos do cartão, e o nds-bootstrap se ele faltar.
# Roda no Windows sem instalar nada: use o "Baixar capas.bat", na raiz do cartão.
param([string]$Cartao = "")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor 3072 # TLS 1.2
Add-Type -AssemblyName System.Drawing
if (-not $Cartao) { $Cartao = Split-Path (Split-Path $PSScriptRoot) }
$Cartao = (Resolve-Path -LiteralPath $Cartao).Path
$dash = Join-Path $Cartao "NossaDash"
$imagens = "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_DS/master"
$bootstrap = "https://api.github.com/repos/DS-Homebrew/nds-bootstrap/releases/latest"
if ($env:NOSSA_DASH_BOOTSTRAP) { $bootstrap = $env:NOSSA_DASH_BOOTSTRAP } # só para testes
foreach ($p in "capas", "fundos", "prints") { New-Item -ItemType Directory -Force -Path (Join-Path $dash $p) | Out-Null }

function Baixar([string]$url) {
	$w = New-Object Net.WebClient
	$w.Headers.Add("User-Agent", "NossaDash")
	try { return , $w.DownloadData($url) } finally { $w.Dispose() }
}

# $null quando a imagem não existe; outros erros (sem internet, por exemplo) seguem para quem chamou
function Buscar-Imagem([string]$pasta, [string]$nome) {
	for ($i = 0; $i -lt 3 -and $nome; $i++) {
		try { $b = Baixar "$imagens/$pasta/$([Uri]::EscapeDataString($nome)).png" }
		catch [Net.WebException] {
			if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 404) { return $null }
			throw
		}
		if ($b.Length -gt 8 -and $b[0] -eq 0x89 -and $b[1] -eq 0x50) { return , $b }
		# algumas são só um atalho para outra: o conteúdo é o nome dela
		$outro = [Text.Encoding]::UTF8.GetString($b).Trim()
		if ($b.Length -gt 300 -or -not $outro.EndsWith(".png")) { return $null }
		$nome = ($outro -split "/")[-1] -replace "\.png$", ""
	}
	return $null
}

function Salvar($imagem, [int]$x, [int]$y, [int]$w, [int]$h, [int]$largura, [int]$altura, [string]$arquivo) {
	$nova = New-Object Drawing.Bitmap $largura, $altura
	$g = [Drawing.Graphics]::FromImage($nova)
	$g.InterpolationMode = "HighQualityBicubic"
	$g.PixelOffsetMode = "HighQuality"
	$g.DrawImage($imagem, (New-Object Drawing.Rectangle 0, 0, $largura, $altura), $x, $y, $w, $h, [Drawing.GraphicsUnit]::Pixel)
	$g.Dispose()
	$codec = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
	$opcoes = New-Object Drawing.Imaging.EncoderParameters 1
	$opcoes.Param[0] = New-Object Drawing.Imaging.EncoderParameter ([Drawing.Imaging.Encoder]::Quality), 90L
	$nova.Save($arquivo, $codec, $opcoes)
	$nova.Dispose()
}

function Codigo([string]$arquivo) {
	$f = [IO.File]::OpenRead($arquivo)
	try {
		$b = New-Object byte[] 18
		if ($f.Read($b, 0, 18) -lt 18) { return "" }
		$c = [Text.Encoding]::ASCII.GetString($b, 12, 4)
		if ($c -cmatch "^[A-Z0-9]{4}$" -and ($b[16] -or $b[17])) { return $c }
		return ""
	} finally { $f.Dispose() }
}

function Tem([string]$pasta, [string]$codigo) {
	foreach ($e in "jpg", "png") { if (Test-Path -LiteralPath (Join-Path $dash "$pasta/$codigo.$e")) { return $true } }
	return $false
}

$nomes = @{}
foreach ($l in [IO.File]::ReadAllLines((Join-Path $PSScriptRoot "nomes.txt"), [Text.Encoding]::UTF8)) {
	$p = $l.Split("`t")
	if ($p.Length -eq 3) { $nomes[$p[0]] = $p }
}

Write-Host "Procurando jogos em $Cartao ..."
$fora = @("NossaDash", "_nds", "System Volume Information", '$RECYCLE.BIN')
$jogos = @()
foreach ($d in Get-ChildItem -LiteralPath $Cartao -Force) {
	if ($d.PSIsContainer -and $fora -notcontains $d.Name) { $jogos += @(Get-ChildItem -LiteralPath $d.FullName -Recurse -Filter *.nds -ErrorAction SilentlyContinue | Where-Object { -not $_.PSIsContainer }) }
	elseif (-not $d.PSIsContainer -and $d.Extension -eq ".nds") { $jogos += $d }
}
$novas = 0; $faltou = @(); $n = 0
foreach ($j in $jogos) {
	$n++
	$c = Codigo $j.FullName
	if (-not $c) { continue } # programa feito em casa: não tem capa
	if ((Tem "capas" $c) -and (Tem "fundos" $c) -and (Tem "prints" $c)) { continue }
	Write-Host ("[{0}/{1}] {2}" -f $n, $jogos.Count, $j.BaseName)
	$quem = $nomes[$c]
	if (-not $quem) { $faltou += $j.BaseName; continue }
	try {
		if (-not (Tem "capas" $c) -or -not (Tem "fundos" $c)) {
			$b = Buscar-Imagem "Named_Boxarts" $quem[1]
			if ($b) {
				$m = New-Object IO.MemoryStream (, $b)
				try { $i = [Drawing.Image]::FromStream($m) } catch { $faltou += $j.BaseName; continue } # arquivo estragado
				if (-not (Tem "capas" $c)) { Salvar $i 0 0 $i.Width $i.Height 160 ([int](160 * $i.Height / $i.Width)) (Join-Path $dash "capas/$c.jpg") }
				if (-not (Tem "fundos" $c)) {
					# sem a faixa da esquerda, no formato da tela
					$x = [int]($i.Width * 0.15); $w = $i.Width - $x; $h = [int]($w * 3 / 4)
					if ($h -gt $i.Height) { $h = $i.Height; $w = [int]($h * 4 / 3) }
					Salvar $i $x ([int](($i.Height - $h) / 2)) $w $h 256 192 (Join-Path $dash "fundos/$c.jpg")
				}
				$i.Dispose(); $m.Dispose()
				$novas++
			} else { $faltou += $j.BaseName }
		}
		if (-not (Tem "prints" $c)) {
			$nome = $quem[2]; if ($nome -eq "=") { $nome = $quem[1] }
			$b = Buscar-Imagem "Named_Snaps" $nome
			if ($b) { [IO.File]::WriteAllBytes((Join-Path $dash "prints/$c.png"), $b) }
		}
		# a dash reduz de novo o que mudou
		Get-ChildItem -LiteralPath (Join-Path $dash "cache") -Recurse -Filter "$c.IMG" -ErrorAction SilentlyContinue | Remove-Item
	} catch {
		Write-Host "Parou: $($_.Exception.Message)" -ForegroundColor Yellow
		Write-Host "Veja a internet e o espaço do cartão e rode de novo: ele continua de onde parou."
		exit 1
	}
}

$nds = Join-Path $Cartao "_nds"
if (-not (Test-Path -LiteralPath (Join-Path $nds "nds-bootstrap-release.nds"))) {
	Write-Host "Baixando o nds-bootstrap, que abre os jogos ..."
	try {
		$r = [Text.Encoding]::UTF8.GetString((Baixar $bootstrap)) | ConvertFrom-Json
		$pacote = $r.assets | Where-Object { $_.name -like "*.zip" } | Select-Object -First 1
		Add-Type -AssemblyName System.IO.Compression
		$m = New-Object IO.MemoryStream (, (Baixar $pacote.browser_download_url))
		$zip = New-Object IO.Compression.ZipArchive $m
		New-Item -ItemType Directory -Force -Path $nds | Out-Null
		$achou = $false
		foreach ($e in $zip.Entries) {
			if ($e.Name -notlike "nds-bootstrap*") { continue }
			$de = $e.Open(); $para = [IO.File]::Create((Join-Path $nds $e.Name))
			try { $de.CopyTo($para) } finally { $para.Dispose(); $de.Dispose() }
			if ($e.Name -eq "nds-bootstrap-release.nds") { $achou = $true }
		}
		if (-not $achou) { throw "o arquivo nds-bootstrap-release.nds não veio no pacote" }
		Write-Host "nds-bootstrap $($r.tag_name) pronto."
	} catch {
		Write-Host "Não deu para baixar o nds-bootstrap: $($_.Exception.Message)" -ForegroundColor Yellow
		Write-Host "Baixe o .zip em https://github.com/DS-Homebrew/nds-bootstrap/releases e copie o nds-bootstrap-release.nds para a pasta _nds do cartão."
	}
}

Write-Host ""
Write-Host "Pronto: $novas jogos ganharam imagens."
if ($faltou.Count) {
	Write-Host "Sem capa na internet ($($faltou.Count)):"
	$faltou | ForEach-Object { Write-Host "  $_" }
	Write-Host "Para estes, ponha uma imagem na pasta NossaDash/minhas e escolha na dash em Editar, Capa."
}
