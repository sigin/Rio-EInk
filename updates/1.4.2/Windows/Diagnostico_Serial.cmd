@echo off
setlocal DisableDelayedExpansion
echo Conecte cabo USB de dados, sem segurar BOOT.
echo Escolha a porta COM normal. Este monitor reconecta durante deep sleep.
set "RIO_PORT="
set /p "RIO_PORT=Porta COM (ex.: COM6): "
setlocal EnableDelayedExpansion
echo(!RIO_PORT!|findstr /I /R /X "COM[0-9][0-9]*" >nul
if errorlevel 1 exit /b 1
echo Ctrl+C encerra. Pressione apenas RESET para iniciar uma consulta.
powershell.exe -NoProfile -Command "$p=$env:RIO_PORT; while($true){ $s=$null; try { $s=[System.IO.Ports.SerialPort]::new($p,115200,[System.IO.Ports.Parity]::None,8,[System.IO.Ports.StopBits]::One); $s.DtrEnable=$true; $s.RtsEnable=$false; $s.Open(); Write-Host ('Conectado: '+$p); while($s.IsOpen){ $v=$s.ReadExisting(); if($v){[Console]::Write($v)}; Start-Sleep -Milliseconds 100; if([System.IO.Ports.SerialPort]::GetPortNames() -notcontains $p){break} } } catch { Write-Host ('Aguardando '+$p) } finally { if($s){$s.Dispose()} }; Start-Sleep -Seconds 2 }"
pause
