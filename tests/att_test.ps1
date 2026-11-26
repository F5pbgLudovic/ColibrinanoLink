$ini = "$env:APPDATA\ColibrinanoLink\reglages.ini"
$res = @{}
foreach ($att in 0, -15, 6, 0) {
    $t = Get-Content $ini -Encoding UTF8 | ForEach-Object { if ($_ -match '^attDb=') { "attDb=$att" } elseif ($_ -match '^attAuto=') { 'attAuto=0' } else { $_ } }
    if (-not ($t -match '^attDb=')) { $t += "attDb=$att" }; Set-Content $ini $t -Encoding UTF8
    $out = "J:\claude\colibrinano\shots\att_$att.txt"; Remove-Item $out -ErrorAction SilentlyContinue
    $env:COLIBRI_PEAKS = $out; $q = Start-Process J:\claude\colibrinano\bin\ColibrinanoLink.exe -PassThru
    for ($i = 0; $i -lt 40; $i++) { Start-Sleep 1; if (Test-Path $out) { break } }; Start-Sleep 3
    $v = Get-Content $out | Select -Skip 1 | ForEach-Object { [double](($_ -split ' ')[1]) } | Sort-Object -Descending | Select -First 12
    $m = ($v | Measure-Object -Average).Average
    "{0,5} dB : niveau moyen des 12 plus fortes raies = {1:N1} dB (n={2})" -f $att, $m, ((Get-Content $out).Count - 1)
}
Remove-Item Env:COLIBRI_PEAKS -ErrorAction SilentlyContinue
