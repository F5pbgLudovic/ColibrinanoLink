# DNR "IA 2" (1.69) : compile RNNoise (Xiph.Org, licence BSD, modele actuel) en bibliotheque statique src\rnnoise\rnnoise2.lib
# (x86, /MT, SSE2 / SSE4.1 / AVX2 choisis au lancement). build.bat la lie dans l'exe : aucune DLL a cote ni a extraire.
# A relancer SEULEMENT pour changer de version de RNNoise : la bibliotheque est gardee dans le depot, les sources officielles non.
#   powershell -ExecutionPolicy Bypass -File src\rnnoise\build-rnnoise.ps1 [-Src <dossier de RNNoise deja telecharge>]
# Sans -Src : sources et modele officiels telecharges dans obj\rnnoise. Version et modele figes, empreinte du modele verifiee.
param([string]$Src = '')
$ErrorActionPreference = 'Stop'
$commit = '70f1d256acd4b34a572f999a05c87bf00b67730d'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$vc = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat'
if (-not $Src) { $Src = Join-Path $root 'obj\rnnoise' }
if (-not (Test-Path (Join-Path $Src 'include\rnnoise.h'))) {
  & git clone -q https://gitlab.xiph.org/xiph/rnnoise.git $Src
  if ($LASTEXITCODE -ne 0) { throw 'telechargement de RNNoise impossible' }
  & git -C $Src checkout -q $commit
}
if ((& git -C $Src rev-parse HEAD) -ne $commit) { throw "version de RNNoise differente de $commit" }
if (-not (Test-Path (Join-Path $Src 'src\rnnoise_data.c'))) {
  $hash = (Get-Content (Join-Path $Src 'model_version') -Raw).Trim()
  $tar = Join-Path $root "obj\rnnoise_data-$hash.tar.gz"
  if (-not (Test-Path $tar)) { Invoke-WebRequest -UseBasicParsing "https://media.xiph.org/rnnoise/models/rnnoise_data-$hash.tar.gz" -OutFile $tar }
  if ((Get-FileHash $tar -Algorithm SHA256).Hash -ne $hash) { throw 'empreinte du modele incorrecte' }
  & "$env:WINDIR\System32\tar.exe" -xzf $tar -C $Src
  if ($LASTEXITCODE -ne 0) { throw 'decompression du modele impossible' }
}

$obj = Join-Path $root 'obj\rnnoise-obj'
if (Test-Path $obj) { Get-ChildItem $obj -Filter *.obj | Remove-Item -Force }
New-Item -ItemType Directory -Force (Join-Path $obj 'compat\x86') | Out-Null
Set-Content -Encoding ASCII (Join-Path $obj 'compat\x86\celt_lpc_sse.h') '/* en-tete cite par celt_lpc.h mais absent du depot RNNoise */'
# DISABLE_DEBUG_FLOAT : sans la copie en virgule flottante des poids (bibliotheque bien plus petite, meme calcul).
$def = '/nologo /c /O2 /MT /Brepro /W1 /wd4244 /wd4305 /DRNNOISE_BUILD /DDISABLE_DEBUG_FLOAT /DRNN_ENABLE_X86_RTCD=1 /DOPUS_X86_MAY_HAVE_SSE2=1 /DOPUS_X86_MAY_HAVE_SSE4_1=1 /DOPUS_X86_MAY_HAVE_AVX2=1 /D_CRT_SECURE_NO_WARNINGS /D__SSE2__'
$inc = "/I`"$Src\include`" /I`"$Src\src`" /Icompat"
$c = 'denoise', 'rnn', 'pitch', 'kiss_fft', 'celt_lpc', 'nnet', 'nnet_default', 'parse_lpcnet_weights', 'rnnoise_data', 'rnnoise_tables', 'x86\x86cpu', 'x86\x86_dnn_map' | ForEach-Object { "`"$Src\src\$_.c`"" }
$bat = Join-Path $obj 'b.bat'
Set-Content -Encoding Default $bat @"
@echo off
call "$vc" x86 >nul 2>&1
cd /d "$obj"
cl $def /MP4 $inc $($c -join ' ') || exit /b 1
cl $def /D__SSE4_1__ $inc "$Src\src\x86\nnet_sse4_1.c" || exit /b 1
cl $def /arch:AVX2 /D__SSE4_1__ /D__FMA__ $inc "$Src\src\x86\nnet_avx2.c" || exit /b 1
"@
& cmd.exe /c "`"$bat`""
if ($LASTEXITCODE -ne 0) { throw 'compilation de RNNoise' }

# cl ecrit le chemin complet de chaque .obj dans le .obj : remplace par des x (bibliotheque publiee, aucun chemin du PC dedans).
$l1 = [Text.Encoding]::GetEncoding(28591)
foreach ($f in Get-ChildItem $obj -Filter *.obj) {
  $s = $l1.GetString([IO.File]::ReadAllBytes($f.FullName)).Replace("$obj\", 'x' * ($obj.Length + 1))
  if ($s.Contains($root)) { throw "chemin du PC reste dans $($f.Name)" }
  [IO.File]::WriteAllBytes($f.FullName, $l1.GetBytes($s))
}
$lib = Join-Path $PSScriptRoot 'rnnoise2.lib'
Set-Content -Encoding Default $bat @"
@echo off
call "$vc" x86 >nul 2>&1
cd /d "$obj"
lib /nologo /Brepro /out:"$lib" *.obj || exit /b 1
"@
& cmd.exe /c "`"$bat`""
if ($LASTEXITCODE -ne 0) { throw 'bibliotheque' }
"OK : $lib ({0:N0} octets)" -f (Get-Item $lib).Length
