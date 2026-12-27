# Fallout 4 Online: dedicated server on a Windows PC that stays on (Windows 10 or 11).
# Run from this folder in an ADMIN PowerShell:   powershell -ExecutionPolicy Bypass -File .\install-server.ps1
# Optional:  -DuckDnsDomain myname -DuckDnsToken <token from duckdns.org>   (a fixed address for a home connection)
#            -MaxPlayers 6   -Port 7779   -ExtraArgs "--friendly-fire"   -RestartAt 05:00   -Rules "..." (the public-server rules)
# What it does: copies F4MPServer.exe to C:\F4MPServer, opens UDP <Port> in Windows Firewall, asks the router to
# forward the port (UPnP; if the router says no, forward it by hand), starts the server now and at every boot (even
# before anyone signs in), restarts it if it stops, and keeps a DuckDNS name pointed at this home's address.
# Run it again any time to update the server or change the settings; the world (session.dat) and bans are kept.
param(
	[int]$Port = 7779,
	[int]$MaxPlayers = 6,
	[string]$ExtraArgs = "",
	# The public server's rules (Fallout 4 Online): each player plays the story on their own, enemies are tougher for groups,
	# the server keeps the time of day, and the daily restart brings the dead back.
	[string]$Rules = "--own-story --group-difficulty 25 --server-clock --reset-dead --companion-fall 60",
	[string]$RestartAt = "05:00",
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
# The helpers run-server.cmd started (the Discord bridge) go too; it starts them again.
Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -like '*discord-bridge.ps1*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep -Seconds 2
Copy-Item "$here\F4MPServer.exe" "$Dir\F4MPServer.exe" -Force
if (Test-Path "$here\server-console.cmd") { Copy-Item "$here\server-console.cmd" "$Dir\server-console.cmd" -Force }
# Bot players (README.txt): the bot and its starter go beside the server, which reads bots.txt (below) if the owner made one.
if (Test-Path "$here\start-bot.cmd") { Copy-Item "$here\start-bot.cmd" "$Dir\start-bot.cmd" -Force }
if (Test-Path "$here\start-ai-player.cmd") { Copy-Item "$here\start-ai-player.cmd" "$Dir\start-ai-player.cmd" -Force }
if (Test-Path "$here\F4MPBot.exe") { Copy-Item "$here\F4MPBot.exe" "$Dir\F4MPBot.exe" -Force }

# Fallout 4 Online: the files beside the server. welcome.txt is said in chat to each player who joins; admin-password.txt
# holds the password for "!login" in chat (made here at random the first time); discord-webhook.txt (made by the owner, from
# Discord: Server Settings > Integrations > Webhooks > Copy Webhook URL) turns the Discord bridge on.
if (Test-Path "$here\discord-bridge.ps1") { Copy-Item "$here\discord-bridge.ps1" "$Dir\discord-bridge.ps1" -Force }
# news.txt: the patch notes (the first line said on join, all of it by !news), the kit's own each update.
if (Test-Path "$here\news.txt") { Copy-Item "$here\news.txt" "$Dir\news.txt" -Force }
# mod-rules.txt: the mods a player needs and may have (anything else is blocked at join).
if (Test-Path "$here\mod-rules.txt") { Copy-Item "$here\mod-rules.txt" "$Dir\mod-rules.txt" -Force }
if (-not (Test-Path "$Dir\welcome.txt")) {
	@(
		"Welcome to Fallout 4 Online! Be kind: no griefing, no cheating, no spam.",
		"Keys: Y chat, F1 menu, F6 players, F8 ping. Type !help in chat for server commands.",
		"Loot from bodies is shared: take turns. Companions and Dogmeat stay with whoever recruits them first; if yours falls, you lose them for good.",
		"The server restarts every day at 5 AM: dead enemies come back."
	) | Set-Content -Path "$Dir\welcome.txt" -Encoding UTF8
}
if (-not (Test-Path "$Dir\admin-password.txt")) {
	$chars = "abcdefghjkmnpqrstuvwxyz23456789".ToCharArray()
	(-join (1..10 | ForEach-Object { $chars | Get-Random })) | Set-Content -Path "$Dir\admin-password.txt" -Encoding ASCII
}
New-Item -ItemType Directory -Force -Path "$Dir\backups" | Out-Null

# The server's command line, kept in one file so the task and the console window start it the same way. Paths are
# relative to the server folder (run-server.cmd runs there): cmd's set /p reads only 1023 characters of it.
$publicArgs = "--welcome-file welcome.txt --companions-file companions.txt --characters-file characters.txt --karma-file karma.txt --events-file events.txt " +
	"--admin-password-file admin-password.txt --admins-file admins.txt --backup-dir backups --backups 7 --no-group-restart"
# (--no-group-restart: upstream 0.38's "everybody down, start again together" stays off; the one server has its own respawn.)
if ($RestartAt -ne "") { $publicArgs += " --restart-at $RestartAt" }
if (Test-Path "$Dir\mod-rules.txt") { $publicArgs += " --mod-rules mod-rules.txt" }
if (Test-Path "$Dir\bots.txt") { $publicArgs += " --bots-file bots.txt" }
# The looks approved for stand-ins (README.txt): a bot player shown as a mod's character.
if (Test-Path "$Dir\looks.txt") { $publicArgs += " --looks-file looks.txt" }
# Fallout 4 Online extras: the leaderboard, the status file and the web port (TCP, same number: status page, crash reports).
$extrasArgs = "--leaderboard-file leaderboard.txt --daily-file daily.txt --mail-file mail.txt --clans-file clans.txt --news-file news.txt --status-file status.json --web-port $Port --reports-dir crash-reports"
$serverArgs = "--port $Port --max-players $MaxPlayers --session-file session.dat --ban-file bans.txt $Rules $publicArgs $extrasArgs $ExtraArgs".Trim()
Set-Content -Path "$Dir\server-args.txt" -Value $serverArgs -Encoding ASCII
# Restarts the server if it stops; its output goes to server.log (the last run's to server-old.log).
@"
@echo off
cd /d "$Dir"
rem Keeps the router's port open (UPnP), and posts joins and leaves to Discord when discord-webhook.txt is there.
if exist "$Dir\kit\upnp-keep.ps1" start "" /min powershell -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File "$Dir\kit\upnp-keep.ps1"
if exist "$Dir\discord-bridge.ps1" start "" /min powershell -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File "$Dir\discord-bridge.ps1" -Dir "$Dir"
:again
rem Read each time round (a hand edit takes effect at the next restart). Paths are relative to this folder:
rem set /p reads at most 1023 characters.
set /p ARGS=<server-args.txt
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
Write-Host "Admin password for !login in the game's chat (keep it to yourself): $((Get-Content "$Dir\admin-password.txt" -TotalCount 1))"
Write-Host "Daily restart at $RestartAt (this PC's time). Backups of the world: $Dir\backups"
