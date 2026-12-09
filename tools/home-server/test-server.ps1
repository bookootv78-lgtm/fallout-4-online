# Quick check, no game needed: a throwaway server on port 7790 (this PC only) and two fake players for 8 seconds.
# Run:  powershell -ExecutionPolicy Bypass -File .\test-server.ps1   (in the folder with F4MPServer.exe and F4MPBot.exe)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here
$server = Start-Process -FilePath ".\F4MPServer.exe" -ArgumentList "--port 7790 --loopback-only" -RedirectStandardOutput "test-server.log" -RedirectStandardError "test-server-err.log" -WindowStyle Hidden -PassThru
Start-Sleep -Seconds 2
$common = "--server 127.0.0.1:7790 --cell 0 --worldspace 0000003C --x -80352 --y 89600 --z 7790 --seconds 8"
$a = Start-Process -FilePath ".\F4MPBot.exe" -ArgumentList "$common --name TestA" -RedirectStandardOutput "test-botA.log" -WindowStyle Hidden -PassThru
$b = Start-Process -FilePath ".\F4MPBot.exe" -ArgumentList "$common --name TestB" -RedirectStandardOutput "test-botB.log" -WindowStyle Hidden -PassThru
$a.WaitForExit(20000) | Out-Null; $b.WaitForExit(20000) | Out-Null
Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 1
Get-Content "test-server.log"
$joined = (Select-String -Path "test-server.log" -Pattern "joined").Count
if ($joined -ge 2) { Write-Host "`nTEST PASSED: $joined fake players joined." -ForegroundColor Green } else { Write-Host "`nTEST FAILED: see test-server.log and test-botA.log" -ForegroundColor Red }
