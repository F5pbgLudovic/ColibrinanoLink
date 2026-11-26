param($id)
$p=Start-Process .\probe2.exe -ArgumentList $id -PassThru -NoNewWindow -RedirectStandardOutput "o$id.txt" -RedirectStandardError "e$id.txt"
if(-not $p.WaitForExit(40000)){$p.Kill(); "ID $id : TIMEOUT"}
Get-Content "o$id.txt"
