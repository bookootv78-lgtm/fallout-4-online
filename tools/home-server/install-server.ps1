# Fallout 4 Online: dedicated server on a Windows PC that stays on (Windows 10 or 11).
# Run from this folder in an ADMIN PowerShell:   powershell -ExecutionPolicy Bypass -File .\install-server.ps1
# Optional:  -DuckDnsDomain myname -DuckDnsToken <token from duckdns.org>   (a fixed address for a home connection)
#            -MaxPlayers 8   -Port 7779   -ExtraArgs "--friendly-fire --group-difficulty 25"
# What it does: copies F4MPServer.exe to C:\F4MPServer, opens UDP <Port> in Windows Firewall, asks the router to
# forward the port (UPnP; if the router says no, forward it by hand), starts the server now and at every boot (even
# before anyone signs in), restarts it if it stops, and keeps a DuckDNS name pointed at this home's address.
# Run it again any time to update the server or change the settings; the world (session.dat) and bans are kept.
param(
	[int]$Port = 7779,
	[int]$MaxPlayers = 8,
	[string]$ExtraArgs = "",
	[string]$DuckDnsDomain = "",
	[string]$DuckDnsToken = "",
	[string]$Dir = "C:\F4MPServer"
)
$ErrorActionPreference = "Stop"
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
	throw "Run this in an administrator PowerShell (right-click PowerShell, Run as administrator)."
}
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not (Test-Path "$here\F4MPServer.exe")) { throw "F4MPServer.exe must be in the same folder as this script." }

Write-Host "1/5 Installing to $Dir"
New-Item -ItemType Directory -Force -Path $Dir | Out-Null
Stop-ScheduledTask -TaskName "Fallout 4 Online server" -ErrorAction SilentlyContinue
Get-Process F4MPServer -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 2
Copy-Item "$here\F4MPServer.exe" "$Dir\F4MPServer.exe" -Force
if (Test-Path "$here\server-console.cmd") { Copy-Item "$here\server-console.cmd" "$Dir\server-console.cmd" -Force }

# The server's command line, kept in one file so the task and the console window start it the same way.
$serverArgs = "--port $Port --max-players $MaxPlayers --session-file `"$Dir\session.dat`" --ban-file `"$Dir\bans.txt`" --leaderboard-file `"$Dir\leaderboard.txt`" --status-file `"$Dir\status.json`" --web-port $Port --reports-dir `"$Dir\crash-reports`" $ExtraArgs".Trim()
Set-Content -Path "$Dir\server-args.txt" -Value $serverArgs -Encoding ASCII
# Restarts the server if it stops; its output goes to server.log (the last run's to server-old.log).
@"
@echo off
cd /d "$Dir"
set /p ARGS=<server-args.txt
:again
if exist server.log move /y server.log server-old.log >nul
F4MPServer.exe %ARGS% > server.log 2>&1 < nul
timeout /t 5 /nobreak >nul
goto again
"@ | Set-Content -Path "$Dir\run-server.cmd" -Encoding ASCII

Write-Host "2/5 Opening UDP $Port in Windows Firewall"
Get-NetFirewallRule -DisplayName "Fallout 4 Online server" -ErrorAction SilentlyContinue | Remove-NetFirewallRule
New-NetFirewallRule -DisplayName "Fallout 4 Online server" -Direction Inbound -Protocol UDP -LocalPort $Port -Action Allow -Profile Any | Out-Null
# The web port (same number, TCP): the website's status page and the launcher's crash reports (F4MPServer --web-port).
Get-NetFirewallRule -DisplayName "Fallout 4 Online web port" -ErrorAction SilentlyContinue | Remove-NetFirewallRule
New-NetFirewallRule -DisplayName "Fallout 4 Online web port" -Direction Inbound -Protocol TCP -LocalPort $Port -Action Allow -Profile Any -Program "$Dir\F4MPServer.exe" | Out-Null

Write-Host "3/5 Asking the router to forward UDP $Port (UPnP)"
$ip = (Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -ne $null -and $_.NetAdapter.Status -eq "Up" } | Select-Object -First 1).IPv4Address.IPAddress
$forwarded = $false
try {
	$upnp = New-Object -ComObject HNetCfg.NATUPnP
	$maps = $upnp.StaticPortMappingCollection
	if ($maps -ne $null) {
		try { $maps.Remove($Port, "UDP") } catch { }
		$maps.Add($Port, "UDP", $Port, $ip, $true, "Fallout 4 Online server") | Out-Null
		$forwarded = $true
	}
} catch { }
if ($forwarded) { Write-Host "   The router forwarded UDP $Port to this PC ($ip)." }
else { Write-Warning "The router didn't accept UPnP. Forward UDP $Port to $ip by hand in the router's settings (Port forwarding), and give this PC a fixed (reserved) IP there too." }

Write-Host "4/5 Starting the server at every boot"
$action = New-ScheduledTaskAction -Execute "cmd.exe" -Argument "/c `"$Dir\run-server.cmd`"" -WorkingDirectory $Dir
$trigger = New-ScheduledTaskTrigger -AtStartup
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 999 -RestartInterval (New-TimeSpan -Minutes 1) -StartWhenAvailable
$principal = New-ScheduledTaskPrincipal -UserId "SYSTEM" -LogonType ServiceAccount -RunLevel Highest
Register-ScheduledTask -TaskName "Fallout 4 Online server" -Action $action -Trigger $trigger -Settings $settings -Principal $principal -Force | Out-Null
Start-ScheduledTask -TaskName "Fallout 4 Online server"
# A PC that sleeps drops every player: keep it awake on mains power.
powercfg /change standby-timeout-ac 0 | Out-Null
powercfg /change hibernate-timeout-ac 0 | Out-Null

Write-Host "5/5 Address"
$public = try { (Invoke-RestMethod -Uri "https://api.ipify.org" -TimeoutSec 10) } catch { "" }
if ($DuckDnsDomain -ne "" -and $DuckDnsToken -ne "") {
	$url = "https://www.duckdns.org/update?domains=$DuckDnsDomain&token=$DuckDnsToken&ip="
	$updater = "$Dir\duckdns-update.ps1"
	"try { Invoke-RestMethod -Uri '$url' -TimeoutSec 20 | Out-File -Encoding ASCII '$Dir\duckdns.log' } catch { `$_ | Out-File -Encoding ASCII '$Dir\duckdns.log' }" | Set-Content -Path $updater -Encoding ASCII
	$a2 = New-ScheduledTaskAction -Execute "powershell.exe" -Argument "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$updater`""
	$t2 = @((New-ScheduledTaskTrigger -Once -At (Get-Date) -RepetitionInterval (New-TimeSpan -Minutes 5)), (New-ScheduledTaskTrigger -AtStartup))
	Register-ScheduledTask -TaskName "Fallout 4 Online DuckDNS" -Action $a2 -Trigger $t2 -Principal $principal -Settings (New-ScheduledTaskSettingsSet -StartWhenAvailable) -Force | Out-Null
	Start-ScheduledTask -TaskName "Fallout 4 Online DuckDNS"
	$address = "$DuckDnsDomain.duckdns.org"
} else {
	$address = $public
	Write-Warning "No DuckDNS name: a home IP can change. Players would need the new one each time. See the -DuckDnsDomain option."
}
Start-Sleep -Seconds 3
Write-Host ""
Get-Content "$Dir\server.log" -ErrorAction SilentlyContinue | Select-Object -First 3
Write-Host ""
if ($Port -ne 7779) { $address = "${address}:$Port" }
Write-Host "Done. Players put this in the launcher's server.txt (or Change server...):  $address"
Write-Host "Note: players on this same home network may need this PC's local address instead: $ip"
Write-Host "Kick/ban/players: run $Dir\server-console.cmd as administrator."
