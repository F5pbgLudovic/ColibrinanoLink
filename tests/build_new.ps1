$b = (Get-Content J:\claude\colibrinano\build.bat -Raw).Replace('/Fe:bin\ColibrinanoLink.exe', '/Fe:bin\ColibrinanoLink_new.exe')
Set-Content "$env:TEMP\build_new.bat" $b -Encoding ASCII
cmd /c "$env:TEMP\build_new.bat" 2>&1 | Select-String -Pattern 'erreur|error' | ForEach-Object { $_.Line }
Get-Item J:\claude\colibrinano\bin\ColibrinanoLink_new.exe | Select LastWriteTime, Length
