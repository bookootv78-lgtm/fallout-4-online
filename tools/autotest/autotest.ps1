# Fallout 4 Online autotest: plays the real game for you, with fake players beside it, and says PASS or FAIL in one line.
#
#   RUN-AUTOTEST.cmd                     (double-click; it runs this)
#   powershell -ExecutionPolicy Bypass -File autotest.ps1 [-Root <Fallout 4 Online folder>] [-LiveServer] [-NoGame] [-NoSoak]
#                                         [-WorldMinutes 6] [-StaySeconds 20] [-KeepGame] [-Dll <a build's F4Multiplayer.dll>]
#
# -Dll tests a build without installing it: that F4Multiplayer.dll replaces the installed one for this run only, and the
# installed one is put back byte for byte at the end. tests\bin\F4Multiplayer.dll is used this way when it is there.
#
# The player in the game is "Real Tester"; the fake players (F4MPBot) are "Fake Tester 1", "Fake Tester 2"...
# By default the game joins a private test server this script starts on this PC (127.0.0.1, port 7862, nobody else can
# reach it) with the public server's rules (PvP opt-in, loot turns, reset of the dead, own story, 6 players). -LiveServer
# joins the server in server.txt instead and starts no fake players (only the checks that touch nobody else).
#
# About 8 minutes, nobody at the keyboard:
#   1. Preflight: the launcher, MO2, the plugin and .NET 4.8 are there; no game is running already.
#   2. For this run only, and put back byte for byte at the end whatever happens: the plugin's test channel on and the
#      name "Real Tester" (MO2\overwrite\F4SE\Plugins\F4Multiplayer.ini), and server.txt pointed at the test server.
#   3. Starts the game the way a player does, through "Fallout 4 Online.exe".
#   4. The start: launcher opens (no .NET error), main menu skipped, in the world, safe time starts and ends, Pip-Boy worn,
#      no god mode, not left unhittable, joined, no fast travel on a server.
#   5. With the fake players: they see Real Tester and Real Tester sees their chat; Real Tester's chat reaches them; a
#      slash command (/need) works; a trade with Fake Tester 1 goes through (5 caps arrive); a hit with PvP off does
#      nothing; after "!pvp on" a hit lands (chip damage); downed, then helped up by Fake Tester 4; a 7th player is turned
#      away (6 is the cap); leave the server and join again with the same player number; the server's events and status
#      files name the players.
#   6. Playing: walks with W, Tab opens and closes the Pip-Boy, a save is made, health above zero, stays up. A bad
#      connection (netsim: 250 ms lag, jitter, 5% loss) for 20 s, and the game must keep answering. Then the fuzz: 300
#      rounds of broken and random server messages fed to the plugin, which must shrug them off.
#   7. Screenshot, quits, then: a new crash report is a FAIL; Papyrus script errors (logging on for the run) are listed.
#   8. The server-only tests: soak.ps1 -Public (loot, companions kept, crash and rejoin, late join) and botsoak.ps1 (a crowd
#      of Fake Testers for 2 minutes, a server restart halfway, memory growth).
#   The player's own saves are set aside for the run (so it is always a new character) and put back byte for byte;
#   every save the game makes during the run (autosaves too) is moved to test-results\<time>\saves.
#   9. Writes test-results\<time>\report.txt, results.json, screenshot.png, the logs, and test-results\latest.txt.
#
# A check the plugin can't answer (an older F4Multiplayer.dll without the `online` test line) is SKIP, not FAIL.
# What it can't tell you: how the game feels, whether two real people see each other move smoothly, whether a fight
# between two people is fair. Those still need two people. It only runs on this PC's own Fallout 4 Online folder.
param(
	[string]$Root = '',
	[switch]$LiveServer,
	[switch]$NoGame,
	[switch]$NoSoak,
	[int]$WorldMinutes = 6,
	[int]$StaySeconds = 20,
	[switch]$KeepGame,
	[string]$Dll = ''
)

$ErrorActionPreference = 'Stop'
$started = Get-Date

# ---- where things are ----
if (-not $Root) {
	$dir = $PSScriptRoot
	while ($dir -and -not (Test-Path (Join-Path $dir 'Fallout 4 Online.exe'))) { $dir = Split-Path $dir -Parent }
	$Root = if ($dir) { $dir } else { Join-Path ([Environment]::GetFolderPath('Desktop')) 'Fallout 4 Online' }
}
$Root = (Resolve-Path $Root).Path.TrimEnd('\')
if ($Root -match '(?i)steamapps\\common\\Fallout 4' -or $Root -match '(?i)^D:\\SteamLibrary') {
	throw "Refusing to test $Root : the autotest only runs on the Fallout 4 Online folder's own copy, never a Steam install."
}
$launcherExe = Join-Path $Root 'Fallout 4 Online.exe'
$mo2 = Join-Path $Root 'MO2'
$pluginDll = Join-Path $mo2 'mods\Fallout 4 Online\F4SE\Plugins\F4Multiplayer.dll'
$modIni = Join-Path $mo2 'overwrite\F4SE\Plugins\F4Multiplayer.ini'
$serverTxt = Join-Path $Root 'server.txt'
$launcherLog = Join-Path $Root 'launcher-log.txt'
$docs = [Environment]::GetFolderPath('MyDocuments')
$f4se = Join-Path $docs 'My Games\Fallout4\F4SE'
# The profile's own saves (the game sees them as __MO_Saves through MO2; on disk they are here).
$saves = Join-Path $mo2 'profiles\Fallout 4 Online\saves'
$pluginLog = Join-Path $f4se 'F4Multiplayer.log'
$tokenFile = Join-Path $f4se 'F4Multiplayer_dev.token'
$launchFile = Join-Path $f4se 'F4Online-launch.txt'
$papyrusLog = Join-Path $docs 'My Games\Fallout4\Logs\Script\Papyrus.0.log'
$profileIni = Join-Path $mo2 'profiles\Fallout 4 Online\Fallout4Custom.ini'
$stamp = $started.ToString('yyyy-MM-dd_HH-mm-ss')
$outDir = Join-Path $Root "test-results\$stamp"
New-Item -ItemType Directory -Force $outDir | Out-Null
$bin = @((Join-Path $PSScriptRoot 'bin'), (Join-Path $Root 'tests\bin')) |
	Where-Object { (Test-Path (Join-Path $_ 'F4MPServer.exe')) -and (Test-Path (Join-Path $_ 'F4MPBot.exe')) } | Select-Object -First 1
$testPort = 7862
if (-not $Dll -and $bin -and (Test-Path (Join-Path $bin 'F4Multiplayer.dll'))) { $Dll = Join-Path $bin 'F4Multiplayer.dll' }
$useTestServer = -not $LiveServer -and [bool]$bin

# ---- checks ----
$results = New-Object System.Collections.Generic.List[object]
function Record([string]$name, [string]$state, [string]$detail) {
	$results.Add([pscustomobject]@{ name = $name; state = $state; detail = $detail })
	$color = @{ PASS = 'Green'; FAIL = 'Red'; SKIP = 'Yellow' }[$state]
	Write-Host ("  {0}  {1}{2}" -f $state, $name, $(if ($detail) { "  ($detail)" } else { '' })) -ForegroundColor $color
}
function Check([string]$name, [bool]$ok, [string]$detail = '') { Record $name $(if ($ok) { 'PASS' } else { 'FAIL' }) $detail }
function Skip([string]$name, [string]$why) { Record $name 'SKIP' $why }
function Note([string]$text) { Write-Host "  ....  $text" -ForegroundColor DarkGray }
function Read-Text([string]$path) {
	if (-not (Test-Path $path)) { return '' }
	$fs = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
	try { (New-Object IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}
function Since-Offset([string]$path, [long]$offset) {
	if (-not (Test-Path $path)) { return '' }
	$fs = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
	try {
		if ($fs.Length -lt $offset) { $offset = 0 }  # the file was started again
		[void]$fs.Seek($offset, 'Begin')
		(New-Object IO.StreamReader($fs)).ReadToEnd()
	} finally { $fs.Close() }
}
function Size-Of([string]$path) { if (Test-Path $path) { (Get-Item $path).Length } else { 0 } }
# Waits up to $seconds for the script block to give $true; gives whether it did.
function Wait-For([int]$seconds, [scriptblock]$test) {
	$end = (Get-Date).AddSeconds($seconds)
	do {
		if (& $test) { return $true }
		Start-Sleep -Milliseconds 700
	} while ((Get-Date) -lt $end)
	return [bool](& $test)
}

# ---- the plugin's test channel (docs/DEV-CHANNEL.md) ----
$devPort = 7790
function Dev([string]$command) {
	try {
		$token = (Get-Content $tokenFile -Raw).Trim()
		$client = New-Object System.Net.Sockets.TcpClient
		$client.Connect('127.0.0.1', $devPort)
		try {
			$stream = $client.GetStream(); $stream.ReadTimeout = 15000
			$writer = New-Object IO.StreamWriter($stream); $writer.NewLine = "`n"; $writer.AutoFlush = $true
			$reader = New-Object IO.StreamReader($stream)
			$writer.WriteLine("auth $token")
			if ($reader.ReadLine() -ne 'ok') { return 'error: auth refused' }
			$writer.WriteLine($command)
			return [string]$reader.ReadLine()
		} finally { $client.Close() }
	} catch { return "error: $($_.Exception.Message)" }
}
function Field([string]$line, [string]$key) {
	$m = [regex]::Match($line, "(?:^|\s)$key=('([^']*)'|\S+)")
	if (-not $m.Success) { return $null }
	if ($m.Groups[2].Success) { return $m.Groups[2].Value }
	return $m.Groups[1].Value
}
function Health { (Dev 'av 00000014 000002D4') -as [double] }
function Game-Running { [bool](Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue) }

# ---- processes this run starts (all stopped at the end) ----
$procs = @{}
function Start-Logged([string]$key, [string]$exe, [string[]]$arguments) {
	$quoted = $arguments | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
	$p = Start-Process -FilePath $exe -ArgumentList $quoted -WorkingDirectory $outDir -WindowStyle Hidden -PassThru `
		-RedirectStandardOutput (Join-Path $outDir "$key.log") -RedirectStandardError (Join-Path $outDir "$key.err.log")
	$null = $p.Handle   # without the handle kept, Windows PowerShell reports no ExitCode once it has exited
	$procs[$key] = $p
	return $p
}
function Bot-Log([string]$key) { Read-Text (Join-Path $outDir "$key.log") }
function Bot-Id([string]$key) { $m = [regex]::Match((Bot-Log $key), '(?m)^welcomed as player (\d+)'); if ($m.Success) { [int]$m.Groups[1].Value } else { 0 } }
$botWhere = @()
function Start-Bot([int]$n, [string[]]$extra) {
	$arguments = @('--server', "127.0.0.1:$testPort", '--name', "Fake Tester $n", '--identity', ('00000000FA4E{0:X4}' -f $n), '--content-hash', $script:hash) + $script:botWhere + $extra
	Start-Logged "fake-tester-$n" (Join-Path $bin 'F4MPBot.exe') $arguments
}

Write-Host ''
Write-Host "Fallout 4 Online autotest  ($Root)" -ForegroundColor Cyan
if ($useTestServer) { Note "private test server on 127.0.0.1:$testPort with fake players ($bin)" }
elseif (-not $LiveServer) { Note 'no F4MPServer.exe + F4MPBot.exe in tests\bin: joining the server in server.txt, no fake players' }

$saved = @{}   # file -> its bytes before the run ($null: it didn't exist)
function Save-File([string]$path) { if (-not $saved.ContainsKey($path)) { $saved[$path] = if (Test-Path $path) { [IO.File]::ReadAllBytes($path) } else { $null } } }
function Set-IniKeys([string]$path, [hashtable]$values) {
	$lines = if (Test-Path $path) { [Collections.Generic.List[string]]([IO.File]::ReadAllLines($path)) } else { New-Object Collections.Generic.List[string] }
	foreach ($key in $values.Keys) {
		$found = $false
		for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match "^\s*$key\s*=") { $lines[$i] = "$key = $($values[$key])"; $found = $true } }
		if (-not $found) { $lines.Add("$key = $($values[$key])") }
	}
	New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
	[IO.File]::WriteAllLines($path, $lines)
}

$hash = '00000000'
$hasOnline = $false
$myId = 0
$testSave = $null
$savesBefore = $null
$savesAside = $false
$dailyOn = $false
# SHA256 of a file with .NET (the Get-FileHash cmdlet is missing from some Windows PowerShell setups).
function Hash-File([string]$path) {
	$sha = [System.Security.Cryptography.SHA256]::Create()
	$stream = [IO.File]::OpenRead($path)
	try { return [BitConverter]::ToString($sha.ComputeHash($stream)) -replace '-', '' } finally { $stream.Dispose(); $sha.Dispose() }
}
try {
	if (-not $NoGame) {
		# ---- 1. preflight ----
		Write-Host 'Preflight'
		Check 'launcher is there' (Test-Path $launcherExe)
		Check 'Mod Organizer 2 is there' (Test-Path (Join-Path $mo2 'ModOrganizer.exe'))
		$dllInfo = if (Test-Path $pluginDll) { $i = Get-Item $pluginDll; "$($i.Length) bytes, $($i.LastWriteTime.ToString('yyyy-MM-dd HH:mm'))" } else { 'missing' }
		Check 'plugin F4Multiplayer.dll is installed' (Test-Path $pluginDll) $dllInfo
		$net = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full' -ErrorAction SilentlyContinue).Release
		Check '.NET Framework 4.8 is installed (the launcher needs it)' ($net -ge 528040) "release $net"
		if (Game-Running) { throw 'Fallout 4 is already running: close it, then run the autotest again.' }
		if (Get-Process -Name 'Fallout 4 Online', 'ModOrganizer', 'f4se_loader' -ErrorAction SilentlyContinue) { throw 'the launcher or Mod Organizer is open: close it, then run the autotest again.' }
		if ($results | Where-Object { $_.state -eq 'FAIL' }) { throw 'preflight failed' }

		# ---- 2. for this run only ----
		if ($Dll) {
			$Dll = (Resolve-Path $Dll).Path
			Save-File $pluginDll
			Copy-Item $Dll $pluginDll -Force
			Note "testing the build $Dll ($((Get-Item $Dll).Length) bytes) in place of the installed plugin, for this run only"
		}
		Save-File $modIni
		Set-IniKeys $modIni @{ bDevChannel = 'true'; sPlayerName = 'Real Tester' }
		# Papyrus (the game's script engine) logs its errors for this run. The keys go in [Papyrus] of the profile's custom ini.
		Save-File $profileIni
		$ini = if (Test-Path $profileIni) { [IO.File]::ReadAllText($profileIni) } else { '' }
		if ($ini -notmatch '(?m)^\[Papyrus\]') { $ini = $ini.TrimEnd() + "`r`n[Papyrus]`r`n" }
		$ini = [regex]::Replace($ini, '(?m)^\s*(bEnableLogging|bEnableTrace|bLoadDebugInformation)\s*=.*\r?\n', '')
		$ini = [regex]::Replace($ini, '(?m)^\[Papyrus\]\r?\n', "[Papyrus]`r`nbEnableLogging=1`r`nbEnableTrace=1`r`nbLoadDebugInformation=1`r`n")
		[IO.File]::WriteAllText($profileIni, $ini)
		# The player's own saves step aside for the run (the game would otherwise load them, and its autosaves and
		# quicksaves reuse their names), so every run is a new character. They come back byte for byte afterwards.
		$stray = @(Get-ChildItem (Join-Path $Root 'test-results') -Directory -ErrorAction SilentlyContinue | ForEach-Object { Join-Path $_.FullName 'player-saves' } |
			Where-Object { @(Get-ChildItem $_ -File -ErrorAction SilentlyContinue).Count })
		if ($stray.Count) { throw "an earlier run left the player's saves in $($stray[0]): move them back to $saves first." }
		$playerSaves = Join-Path $outDir 'player-saves'
		$savesBefore = @{}
		foreach ($f in @(Get-ChildItem $saves -File -ErrorAction SilentlyContinue)) {
			if (-not (Test-Path $playerSaves)) { New-Item -ItemType Directory -Force $playerSaves | Out-Null }
			$h = Hash-File $f.FullName
			Move-Item $f.FullName $playerSaves -ErrorAction Stop
			$savesBefore[$f.Name] = $h
		}
		$savesAside = $true   # from here on, whatever is in the saves folder was made by the run
		Note "$($savesBefore.Count) of the player's save file(s) set aside for the run in $playerSaves"
		if ($useTestServer) {
			Save-File $serverTxt
			[IO.File]::WriteAllText($serverTxt, "# Fallout 4 Online autotest (put back after the run)`r`n127.0.0.1:$testPort`r`n")
			# A server new enough for the daily login reward (0.4.9) pays it to Real Tester; its files go in the results.
			$serverExe = Join-Path $bin 'F4MPServer.exe'
			$script:dailyOn = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($serverExe)).Contains('--daily-file')
			# The one server keeps upstream 0.38's group restart off (install-server.ps1 passes --no-group-restart): so does the test server.
			$serverText = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($serverExe))
			$groupRestart = if ($serverText.Contains('--no-group-restart')) { @('--no-group-restart') } else { @() }
			$daily = if ($script:dailyOn) { @('--daily-file', (Join-Path $outDir 'daily.txt'), '--mail-file', (Join-Path $outDir 'mail.txt'), '--clans-file', (Join-Path $outDir 'clans.txt')) } else { @() }
			Start-Logged 'server' $serverExe (@($daily) + @($groupRestart) + @('--port', "$testPort", '--loopback-only', '--max-players', '6', '--pvp', '--loot-turns',
				'--reset-dead', '--own-story', '--no-spawn-shield', '--events-file', (Join-Path $outDir 'events.txt'),
				'--companions-file', (Join-Path $outDir 'companions.txt'), '--status-file', (Join-Path $outDir 'status.json'),
				'--session-file', (Join-Path $outDir 'session.dat'))) | Out-Null
			Start-Sleep 2
			Check 'test server starts' (-not $procs['server'].HasExited) $(if ($procs['server'].HasExited) { "exited with code $($procs['server'].ExitCode)" } else { "127.0.0.1:$testPort" })
		}
		if (Test-Path $tokenFile) { Remove-Item $tokenFile -Force -ErrorAction SilentlyContinue }
		$crashBefore = @(Get-ChildItem $f4se -Filter 'F4Multiplayer-crash-*.txt' -ErrorAction SilentlyContinue | ForEach-Object Name)
		$launcherLogAt = Size-Of $launcherLog

		# ---- 3. start it like a player ----
		Write-Host 'Starting the game through the launcher'
		Start-Process -FilePath $launcherExe -WorkingDirectory $Root | Out-Null
		$launcherError = ''
		$opened = Wait-For 30 { (Since-Offset $launcherLog $launcherLogAt) -match 'start v' }
		$newLauncher = Since-Offset $launcherLog $launcherLogAt
		if ($newLauncher -match '(?im)^.*(error|exception).*$') { $launcherError = $Matches[0].Trim() }
		Check 'launcher opens (no .NET error)' ($opened -and -not $launcherError) $(if ($launcherError) { $launcherError } elseif (-not $opened) { 'no "start" line in launcher-log.txt after 30 s' } else { '' })

		$gameUp = Wait-For 180 { Game-Running }
		Check 'launcher starts Fallout 4' $gameUp $(if (-not $gameUp) { 'no Fallout4.exe after 3 minutes' } else { '' })
		if (-not $gameUp) { throw 'the game never started' }
		$gameAt = Get-Date

		# ---- 4. the start ----
		Write-Host "Waiting for Real Tester to be in the world (up to $WorldMinutes min)"
		$script:status = ''
		[void](Wait-For ($WorldMinutes * 60) { if (-not (Game-Running)) { return $true }; if (Test-Path $tokenFile) { $script:status = Dev 'status' }; $script:status -match 'ingame=true' })
		$inWorld = $script:status -match 'ingame=true'
		$loadSeconds = [int]((Get-Date) - $gameAt).TotalSeconds
		Check 'Real Tester gets into the world' $inWorld $(if ($inWorld) { "$loadSeconds s after the game started" } elseif (-not (Game-Running)) { 'the game closed or crashed while loading' } else { "still not in the world: $($script:status)" })
		if (-not $inWorld) { throw 'not in the world' }

		$online = Dev 'online'
		$hasOnline = $online -notmatch '^error'
		if (-not $hasOnline) { Note "this plugin has no 'online' test line (older build): some checks read the log, others are SKIP" }

		Write-Host 'The start: safe time, Pip-Boy, server'
		$sawGrace = $false; $graceOver = $false; $pipboy = $false; $joined = $false; $noTravel = $false; $newCharacter = $false
		$startDeadline = (Get-Date).AddMinutes(5)
		$until = (Get-Date).AddSeconds(80)
		while ((Get-Date) -lt $until -and (Get-Date) -lt $startDeadline -and (Game-Running)) {
			if ($hasOnline) {
				$online = Dev 'online'
				$phase = Field $online 'phase'
				# A new character (no save yet): the fast start's menus wait for a player. Take the defaults, and the first pack.
				if ($phase -eq 'looks') { $newCharacter = $true; if ((Dev 'menus') -match 'open=[^ ]*LooksMenu') { [void](Dev 'menu LooksMenu hide') } }
				elseif ($phase -eq 'special') { $newCharacter = $true; if ((Dev 'menus') -match 'open=[^ ]*SPECIALMenu') { [void](Dev 'menu SPECIALMenu hide') } }
				elseif ($phase -eq 'pack') { $newCharacter = $true; if ((Dev 'menus') -match 'open=[^ ]*MessageBoxMenu') { [void](Dev 'focus'); [void](Dev 'key 0D 100'); Start-Sleep 2 } }
				if ($phase -in 'looks', 'special', 'pack', 'move', 'clear', 'wait_world') { $until = (Get-Date).AddSeconds(80) }
				if ($phase -eq 'grace' -or ((Field $online 'ghost') -eq '1' -and [int](Field $online 'graceLeft') -gt 0)) { $sawGrace = $true }
				if ($sawGrace -and $phase -ne 'grace' -and (Field $online 'ghost') -eq '0') { $graceOver = $true }
				if ((Field $online 'pipboyWorn') -eq '1') { $pipboy = $true }
				if ((Field $online 'link') -eq 'joined') { $joined = $true }
				if ((Field $online 'noTravel') -eq '1') { $noTravel = $true }
			} else {
				$log = Read-Text $pluginLog
				if ($log -match 'grace period|unhittable') { $sawGrace = $true }
				if ($log -match 'grace period over') { $graceOver = $true }
				if ((Dev 'equipped') -match '00021B3B') { $pipboy = $true }
				if ((Dev 'net') -match '(?i)status=joined') { $joined = $true }
			}
			if ($graceOver -and $pipboy -and $joined -and ($noTravel -or -not $hasOnline)) { break }
			Start-Sleep 1
		}
		if ($newCharacter) {
			# With no pack from the server, the plugin offers the choice itself a minute after joining: take the first.
			$packTaken = Wait-For 100 {
				if ((Dev 'menus') -match 'open=[^ ]*MessageBoxMenu') {
					# Answer the box as a click on its first button would (Enter doesn't reach a message box); an older
					# plugin without `online press` gets Enter.
					if ((Dev 'online press 0') -eq 'pressed') { Start-Sleep 1; if ((Dev 'menus') -match 'open=[^ ]*MessageBoxMenu') { [void](Dev 'menu MessageBoxMenu hide') } }
					else { [void](Dev 'focus'); [void](Dev 'key 0D 100') }
					Start-Sleep 2
				}
				(Field (Dev 'online') 'pack') -eq 'taken'
			}
			Check 'new character: looks, S.P.E.C.I.A.L. and starter pack get through' $packTaken (Dev 'online')
			# The pack starts a new safe time: wait it out, so the hits below count.
			[void](Wait-For 45 { (Field (Dev 'online') 'ghost') -eq '0' })
		}
		Check 'safe time starts (unhittable at the start)' $sawGrace
		Check 'safe time ends (can be hurt again)' $graceOver $(if (-not $graceOver) { "still: $online" } else { '' })
		Check 'Pip-Boy is worn' $pipboy
		$status = Dev 'status'
		Check 'no god mode' ($status -match 'god=false') $status
		if ($hasOnline) { Check 'not left unhittable (ghost off)' ((Field (Dev 'online') 'ghost') -eq '0') } else { Skip 'not left unhittable (ghost off)' 'older plugin' }
		$netLine = Dev 'net'
		Check 'joined the server' $joined (Field $netLine 'server')
		if ($hasOnline) { Check 'no fast travel on the server' $noTravel } else { Skip 'no fast travel on the server' 'older plugin' }
		$log = Read-Text $pluginLog
		Check 'main menu skipped' ($log -notmatch 'main menu is still up after') "launch file: $((Read-Text $launchFile).Trim())"
		if ($useTestServer -and $script:dailyOn) {
			$paid = Wait-For 90 { (Read-Text $pluginLog) -match 'Extras: daily login reward, (\d+) caps' }
			Check 'daily login reward arrives (first join today)' $paid ([regex]::Match((Read-Text $pluginLog), 'Extras: daily login reward, \d+ caps').Value)
		}
		# The fast start puts a new character in Diamond City's market (a plugin with that start logs where it landed).
		$market = [regex]::Match($log, 'AltStart: really in Diamond City after .*?worldspace ([0-9A-F]{8})')
		if ($log -match 'AltStart: the market was not reached') { Check 'starts inside the Diamond City market' $false 'the log says the market was not reached (the gate outside was used)' }
		elseif ($market.Success) { Check 'starts inside the Diamond City market' ($market.Groups[1].Value -ne '0000003C') $market.Value }
		else { Skip 'starts inside the Diamond City market' 'no market line in the log (older plugin, or not a new character)' }
		$myId = [int](Field $netLine 'id')
		$hash = Field $netLine 'hash'

		# ---- 5. with the fake players ----
		if ($useTestServer -and $joined) {
			Write-Host 'Fake Testers join'
			$pos = Dev 'pos'
			$st = Dev 'status'
			$script:botWhere = if ((Field $st 'interior') -eq 'true') { @('--cell', (Field $st 'cell')) } else { @('--worldspace', (Field $st 'worldspace')) }
			$script:botWhere += @('--x', (Field $pos 'x'), '--y', (Field $pos 'y'), '--z', (Field $pos 'z'), '--radius', '250', '--speed', '120')
			Start-Bot 1 @('--seconds', '400', '--trader', '5', '--chat', 'hello from Fake Tester 1') | Out-Null
			Start-Bot 2 @('--seconds', '400', '--chat', '!pvp on', '--hit-player', "${myId}:100:p", '--hit-delay', '50') | Out-Null
			Start-Bot 3 @('--seconds', '400', '--hit-player', "${myId}:100:p", '--hit-delay', '8') | Out-Null
			$botsIn = Wait-For 20 { (Bot-Id 'fake-tester-1') -and (Bot-Id 'fake-tester-2') -and (Bot-Id 'fake-tester-3') }
			Check 'Fake Testers 1-3 join the test server' $botsIn ((1..3 | ForEach-Object { "FT$_=player $(Bot-Id "fake-tester-$_")" }) -join ', ')
			$sees = Wait-For 15 { (Bot-Log 'fake-tester-1') -match "(?m)^player joined: $myId Real Tester" }
			Check 'Fake Tester 1 sees Real Tester join' $sees

			if ($hasOnline) {
				$heard = Wait-For 15 { (Dev 'online chatlog') -match 'hello from Fake Tester 1' }
				Check "Real Tester sees Fake Tester 1's chat" $heard
				[void](Dev 'online chat hello from Real Tester')
				$out = Wait-For 10 { (Bot-Log 'fake-tester-1') -match "(?m)^chat: (player ${myId}|Real Tester): hello from Real Tester" }
				Check "Real Tester's chat reaches the Fake Testers" $out
				[void](Dev 'online chat /need')
				$roll = Wait-For 10 { (Bot-Log 'fake-tester-1') -match '\[Loot roll\] need' }
				Check 'slash command /need works (loot roll in chat)' $roll

				# PvP off: Fake Tester 3's hit (8 s after Real Tester was announced to it) must do nothing.
				$h0 = Health
				[void](Wait-For 20 { (Bot-Log 'fake-tester-3') -match 'reporting player hit' })
				Start-Sleep 3
				$h1 = Health
				$ft3Hit = (Bot-Log 'fake-tester-3') -match 'reporting player hit'
				Check 'PvP off: a Fake Tester hit does nothing' ($ft3Hit -and $h1 -ge $h0 - 0.5) "health $h0 -> $h1$(if (-not $ft3Hit) { ', the hit was never sent' })"

				# Trade with Fake Tester 1: it offers 5 caps, Real Tester offers nothing.
				$ft1 = Bot-Id 'fake-tester-1'
				$caps0 = [int](Field (Dev 'online trade') 'myCaps')
				[void](Dev "online trade ask $ft1")
				$offered = Wait-For 15 { (Field (Dev 'online trade') 'theirCaps') -eq '5' }
				if ($offered) { [void](Dev 'online trade offer 0'); Start-Sleep 1; [void](Dev 'online trade confirm') }
				$traded = Wait-For 20 { [int](Field (Dev 'online trade') 'myCaps') -ge $caps0 + 5 }
				Check 'trade with Fake Tester 1 goes through (5 caps arrive)' $traded "caps $caps0 -> $(Field (Dev 'online trade') 'myCaps')$(if (-not $offered) { ', Fake Tester 1 never offered' })"
				if (-not $traded) { [void](Dev 'online trade cancel') }

				# PvP on: Real Tester and Fake Tester 2 both opted in; its hit (50 s after the announce) lands as chip damage.
				[void](Dev 'online chat !pvp on')
				$pvpOn = Wait-For 10 { (Dev 'online chatlog') -match 'Real Tester turned PvP on' }
				Check 'Real Tester turns PvP on (!pvp on)' $pvpOn
				$h0 = Health
				$hit = Wait-For 70 { (Bot-Log 'fake-tester-2') -match 'reporting player hit' }
				Start-Sleep 3
				$h1 = Health
				Check 'PvP on: a Fake Tester hit lands' ($hit -and $h1 -lt $h0) "health $h0 -> $h1"
			} else {
				foreach ($n in "Real Tester sees Fake Tester 1's chat", "Real Tester's chat reaches the Fake Testers", 'slash command /need works', 'PvP off: a Fake Tester hit does nothing', 'trade with Fake Tester 1', 'PvP on: a Fake Tester hit lands') { Skip $n 'older plugin' }
			}

			# Downed, then helped up by Fake Tester 4.
			Write-Host 'Downed and helped up'
			# Fake Tester 4 comes in right beside Real Tester (the server takes a help-up only from close by).
			$posNow = Dev 'pos'
			$script:botWhere = @($script:botWhere | Select-Object -First 2) + @('--x', (Field $posNow 'x'), '--y', (Field $posNow 'y'), '--z', (Field $posNow 'z'), '--radius', '40', '--speed', '60')
			$logAt = Size-Of $pluginLog
			[void](Dev 'console player.kill')
			$down = Wait-For 12 { (Since-Offset $pluginLog $logAt) -match 'Downed: down;' }
			Check 'a lethal hit downs Real Tester (no reload)' $down
			if ($down) {
				Start-Bot 4 @('--seconds', '90', '--revive', "$myId") | Out-Null
				$up = Wait-For 25 { (Since-Offset $pluginLog $logAt) -match 'Downed: up again' }
				Check 'Fake Tester 4 helps Real Tester up' $up
				if (-not $up) { [void](Wait-For 40 { (Since-Offset $pluginLog $logAt) -match 'Downed: up again' }) }
			}
			Check 'still in the world after the down' ((Dev 'status') -match 'ingame=true')

			# Player cap: Real Tester + Fake Testers 1-5 = 6; Fake Tester 6 is turned away.
			Write-Host 'Player cap'
			if (-not $procs.ContainsKey('fake-tester-4')) { Start-Bot 4 @('--seconds', '90') | Out-Null }
			Start-Bot 5 @('--seconds', '90') | Out-Null
			[void](Wait-For 15 { (Bot-Id 'fake-tester-4') -and (Bot-Id 'fake-tester-5') })
			$p6 = Start-Bot 6 @('--seconds', '20')
			[void]$p6.WaitForExit(30000)
			Check 'a 7th player is turned away (cap 6)' ($p6.HasExited -and $p6.ExitCode -eq 3) "Fake Tester 6 exit code $(if ($p6.HasExited) { $p6.ExitCode } else { 'still running' })"

			# Leave and join again.
			Write-Host 'Reconnect'
			[void](Dev 'net leave')
			$left = Wait-For 10 { (Bot-Log 'fake-tester-1') -match "(?m)^player left: $myId\r?$" }
			[void](Dev "net connect 127.0.0.1:$testPort")
			$back = Wait-For 40 { (Dev 'net') -match 'status=joined' }
			$newId = [int](Field (Dev 'net') 'id')
			Check 'leaves the server and joins again' ($left -and $back) "$(if (-not $left) { 'Fake Tester 1 never saw the leave; ' })back: $back"
			Check 'keeps the same player number after rejoining' ($back -and $newId -eq $myId) "was $myId, now $newId"

			# The server's own files.
			Start-Sleep 11   # the status file is written every 10 s
			$events = Read-Text (Join-Path $outDir 'events.txt')
			Check 'events file names Real Tester and the Fake Testers' (($events -match 'join Real Tester') -and ($events -match 'join Fake Tester 1')) (($events -split "`n" | Select-Object -First 3) -join ' / ')
			$statusJson = Read-Text (Join-Path $outDir 'status.json')
			Check 'status file lists the players' ($statusJson -match 'Real Tester') "$(([regex]::Match($statusJson, '"playerCount": \d+')).Value)"
		} elseif (-not $useTestServer) {
			Skip 'fake players (chat, trade, PvP, revive, cap, reconnect)' $(if ($LiveServer) { '-LiveServer: no fake players on the real server' } else { 'no F4MPServer.exe + F4MPBot.exe in tests\bin' })
		}

		# ---- 6. playing ----
		Write-Host 'Playing: walk, Pip-Boy, save'
		# Any message box still up (the starter pack, the death rule's notice...) holds the controls: close each, until
		# none has come back for 3 s.
		$quiet = 0; $boxEnd = (Get-Date).AddSeconds(20)
		while ($quiet -lt 3 -and (Get-Date) -lt $boxEnd) {
			if ((Dev 'menus') -match 'open=[^ ]*MessageBoxMenu') { [void](Dev 'menu MessageBoxMenu hide'); $quiet = 0 } else { $quiet++ }
			Start-Sleep 1
		}
		$focus = Dev 'focus'
		$menusNow = Dev 'menus'
		$before = Dev 'pos'
		[void](Dev 'key 57 1500')   # W
		Start-Sleep 3
		$after = Dev 'pos'
		$moved = 0.0
		try {
			$dx = [double](Field $after 'x') - [double](Field $before 'x'); $dy = [double](Field $after 'y') - [double](Field $before 'y')
			$moved = [Math]::Sqrt($dx * $dx + $dy * $dy)
		} catch { }
		Check 'Real Tester walks with W' ($moved -gt 40) (("moved {0:N0} units" -f $moved) + "; focus: $focus; $menusNow")

		[void](Dev 'key 09 120')    # Tab: Pip-Boy up
		$open = Wait-For 8 { (Dev 'menus') -match 'open=[^ ]*PipboyMenu' }
		Check 'Tab opens the Pip-Boy' $open $(if (-not $open) { Dev 'menus' } else { '' })
		[void](Dev 'key 09 120')    # Tab again: down
		$closed = Wait-For 8 { (Dev 'menus') -notmatch 'open=[^ ]*PipboyMenu' }
		Check 'Tab closes the Pip-Boy' $closed
		if (-not $closed) { [void](Dev 'menu PipboyMenu hide') }

		$testSave = Join-Path $saves 'F4OAutotest.fos'
		[void](Dev 'console save F4OAutotest')
		$savedOk = Wait-For 20 { Test-Path $testSave }
		Check 'the game saves' $savedOk 'moved out of the saves folder after the run'

		$health = Health
		Check 'health above zero' ($health -gt 0) "health $health"

		Write-Host "Staying in the world $StaySeconds s"
		[void](Wait-For $StaySeconds { -not (Game-Running) })
		Check 'game stays up in the world' (Game-Running)

		# Input must not leak through the Pip-Boy: with a weapon drawn and the Pip-Boy open (FallSouls keeps it unpaused), clicks
		# and the wheel must not fire or zoom. Every projectile launch is written to the plugin log meanwhile (launchlog).
		Write-Host 'Pip-Boy input leak: clicks and wheel with a weapon drawn'
		$drawn = (Dev 'draw on') -notmatch '^error'
		Start-Sleep 2
		if (-not ($drawn -and (Dev 'equipped') -match 'drawn=true')) { Skip 'no firing or zoom through the open Pip-Boy' 'no weapon to draw' } else {
			$viewBefore = Dev 'status'
			[void](Dev 'key 09 120')
			$pipOpen = Wait-For 8 { (Dev 'menus') -match 'open=[^ ]*PipboyMenu' }
			$logAt = Size-Of $pluginLog
			[void](Dev 'launchlog 50')
			if ($pipOpen) {
				foreach ($i in 1..3) { [void](Dev 'click 120'); Start-Sleep -Milliseconds 600 }
				[void](Dev 'mouse wheel 120'); Start-Sleep -Milliseconds 600; [void](Dev 'mouse wheel -120'); Start-Sleep 2
			}
			[void](Dev 'launchlog 0'); [void](Dev 'log flush')
			$launches = @([regex]::Matches((Since-Offset $pluginLog $logAt), '(?m)launchlog #\d+:')).Count
			[void](Dev 'key 09 120')
			[void](Wait-For 8 { (Dev 'menus') -notmatch 'open=[^ ]*PipboyMenu' })
			[void](Dev 'draw off')
			if (-not $pipOpen) { Skip 'no firing or zoom through the open Pip-Boy' 'the Pip-Boy did not open' }
			else { Check 'no firing through the open Pip-Boy (3 clicks, wheel)' ($launches -eq 0) "$launches projectile launch(es) logged" }
		}

		# A bad connection for 20 s: friends' movement arrives late, out of order and with gaps.
		Write-Host 'Bad connection (netsim) for 20 s'
		$ns = Dev 'netsim 250 60 5 600 3'
		if ($ns -match '^error') { Skip 'game keeps answering on a bad connection' $ns } else {
			$slowest = 0
			$end = (Get-Date).AddSeconds(20)
			while ((Get-Date) -lt $end -and (Game-Running)) {
				$t = Get-Date; [void](Dev 'status'); $slowest = [Math]::Max($slowest, ((Get-Date) - $t).TotalMilliseconds); Start-Sleep 1
			}
			[void](Dev 'netsim off')
			Check 'game keeps answering on a bad connection' ((Game-Running) -and $slowest -lt 5000) ("slowest answer {0:N0} ms" -f $slowest)
		}

		# The fuzz: broken and random server messages; the game must shrug them off.
		Write-Host 'Fuzz: 300 rounds of broken server messages'
		$fz = Dev 'fuzz 300 7'
		Start-Sleep 3
		Check 'plugin shrugs off broken server messages (fuzz)' (($fz -match 'still here') -and ((Dev 'status') -match 'ingame=true')) $fz
		$fr = Dev 'frames'
		if ($fr -notmatch '^error') { Note "frames: $fr" }

		# ---- 7. screenshot, quit, logs ----
		try {
			Add-Type -AssemblyName System.Windows.Forms, System.Drawing
			$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
			$bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
			$g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
			$small = New-Object System.Drawing.Bitmap $bmp, 1280, ([int]($b.Height * 1280 / $b.Width))
			$small.Save((Join-Path $outDir 'screenshot.png'), [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose(); $small.Dispose()
		} catch { Note "no screenshot: $($_.Exception.Message)" }

		if (-not $KeepGame -and (Game-Running)) {
			Write-Host 'Quitting the game'
			[void](Dev 'console qqq')
			$quitOk = Wait-For 60 { -not (Game-Running) }
			if (-not $quitOk) { Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue | Stop-Process -Force }
			Check 'game quits cleanly' $quitOk
		}

		$crashAfter = @(Get-ChildItem $f4se -Filter 'F4Multiplayer-crash-*.txt' -ErrorAction SilentlyContinue | ForEach-Object Name)
		$newCrashes = @($crashAfter | Where-Object { $crashBefore -notcontains $_ })
		Check 'no crash report' ($newCrashes.Count -eq 0) ($newCrashes -join ', ')
		$log = Read-Text $pluginLog
		$errors = @([regex]::Matches($log, '(?m)^.*\] \[(E|C)\] .*$') | ForEach-Object { $_.Value.Trim() })
		if ($errors.Count) { Note "$($errors.Count) error line(s) in F4Multiplayer.log (first: $($errors[0]))" }
		$pap = Read-Text $papyrusLog
		if ($pap) {
			Copy-Item $papyrusLog (Join-Path $outDir 'Papyrus.0.log') -ErrorAction SilentlyContinue
			$papErrors = @([regex]::Matches($pap, '(?m)^.*error:.*$') | ForEach-Object { $_.Value.Trim() } | Select-Object -Unique)
			$ours = @($papErrors | Where-Object { $_ -match '(?i)F4MP|Fallout ?4 ?Online|AltStart|Online' })
			Check 'no Papyrus script errors from Fallout 4 Online' ($ours.Count -eq 0) $(if ($ours.Count) { $ours[0] } else { "$($papErrors.Count) from the game or other mods, listed in Papyrus.0.log" })
		} else { Skip 'no Papyrus script errors from Fallout 4 Online' 'no Papyrus log written' }
		foreach ($c in $newCrashes) { Copy-Item (Join-Path $f4se $c) $outDir -ErrorAction SilentlyContinue }
	}
} catch {
	Check 'run finished' $false $_.Exception.Message
} finally {
	if (-not $NoGame) {
		if (-not $KeepGame -and (Game-Running)) { Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3 }
		foreach ($p in $procs.Values) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }
		# Every file as it was, whatever happened.
		foreach ($path in @($saved.Keys)) {
			try {
				if ($null -ne $saved[$path]) { [IO.File]::WriteAllBytes($path, $saved[$path]) }
				elseif (Test-Path $path) { Remove-Item $path -Force }
			} catch { Write-Host "Could not put $path back: $($_.Exception.Message)" -ForegroundColor Red }
		}
		# Every save made during the run (ours and autosaves) goes to the results; then the player's own come back.
		if ($null -ne $savesBefore) {
			# Only once all the player's saves were set aside is the folder the run's alone; before that, what is left there is the player's, untouched.
			$runSaves = if ($savesAside) { @(Get-ChildItem $saves -File -ErrorAction SilentlyContinue) } else { @() }
			if ($runSaves.Count) {
				$keep = Join-Path $outDir 'saves'
				New-Item -ItemType Directory -Force $keep | Out-Null
				foreach ($f in $runSaves) { Move-Item $f.FullName $keep -Force -ErrorAction SilentlyContinue }
				Note "$($runSaves.Count) save file(s) made during the run moved to $keep"
			}
			$bad = @()
			foreach ($name in @($savesBefore.Keys)) {
				$from = Join-Path $playerSaves $name
				try { Move-Item $from $saves -ErrorAction Stop } catch { $bad += $name; continue }
				if ((Hash-File (Join-Path $saves $name)) -ne $savesBefore[$name]) { $bad += $name }
			}
			if ($savesBefore.Count) {
				Check "the player's $($savesBefore.Count) save file(s) are back, byte for byte" ($bad.Count -eq 0) ($(if ($bad.Count) { "not back: $($bad -join ', ') (look in $playerSaves)" } else { '' }))
				if ($bad.Count -eq 0) { Remove-Item $playerSaves -Force -ErrorAction SilentlyContinue }
			}
		}
		Copy-Item $pluginLog (Join-Path $outDir 'F4Multiplayer.log') -ErrorAction SilentlyContinue
		Copy-Item $launcherLog (Join-Path $outDir 'launcher-log.txt') -ErrorAction SilentlyContinue
	}
}

# ---- 8. the server alone with fake players ----
if (-not $NoSoak) {
	$soak = @((Join-Path $PSScriptRoot 'soak.ps1'), (Join-Path (Split-Path $PSScriptRoot -Parent) 'soak.ps1')) | Where-Object { Test-Path $_ } | Select-Object -First 1
	if ($soak -and $bin) {
		Write-Host 'Server test with fake players'
		$shell = if (Get-Command pwsh -ErrorAction SilentlyContinue) { 'pwsh' } else { 'powershell' }
		$soakOut = & $shell -NoProfile -ExecutionPolicy Bypass -File $soak -Bin $bin -Public -Seconds 45 -Port 7861 2>&1 | Out-String
		$soakOut | Set-Content (Join-Path $outDir 'server-test.txt')
		$line = ($soakOut -split "`r?`n" | Where-Object { $_ -match 'SOAK (PASS|FAIL)' } | Select-Object -Last 1)
		Check 'server test with fake players (loot, companions, rejoin, late join)' ($line -match 'PASS') $line
		$botsoak = Join-Path (Split-Path $soak -Parent) 'botsoak.ps1'
		if (Test-Path $botsoak) {
			Write-Host 'Crowd test: Fake Testers for 2 minutes, server restart halfway'
			$crowdOut = & $shell -NoProfile -ExecutionPolicy Bypass -File $botsoak -Bin $bin -Minutes 2 2>&1 | Out-String
			$crowdOut | Set-Content (Join-Path $outDir 'crowd-test.txt')
			$line = ($crowdOut -split "`r?`n" | Where-Object { $_ -match 'BOTSOAK (PASS|FAIL)' } | Select-Object -Last 1)
			Check 'crowd test (restart, memory, rejoins)' ($line -match 'PASS') $line
		}
	} else {
		Skip 'server test with fake players' 'no F4MPServer.exe + F4MPBot.exe in tests\bin'
	}
}

# ---- 9. the verdict ----
$failed = @($results | Where-Object { $_.state -eq 'FAIL' })
$skipped = @($results | Where-Object { $_.state -eq 'SKIP' })
$passed = @($results | Where-Object { $_.state -eq 'PASS' })
$minutes = [Math]::Round(((Get-Date) - $started).TotalMinutes, 1)
$skipText = if ($skipped.Count) { ", $($skipped.Count) skipped" } else { '' }
$verdict = if ($failed.Count -eq 0) { "PASS: $($passed.Count) checks passed$skipText in $minutes min" } else { "FAIL: $($failed.Count) of $($results.Count) checks failed$skipText in $minutes min - " + (($failed | ForEach-Object { $_.name }) -join '; ') }
$report = @("Fallout 4 Online autotest $stamp", $verdict, '') + ($results | ForEach-Object { "{0}  {1}{2}" -f $_.state, $_.name, $(if ($_.detail) { "  ($($_.detail))" } else { '' }) }) +
	@('', 'Not checked by a program: how it feels to play, two real people seeing each other move, fair fights between people.')
$report | Set-Content (Join-Path $outDir 'report.txt')
[pscustomobject]@{ when = $stamp; pass = ($failed.Count -eq 0); verdict = $verdict; checks = $results } | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $outDir 'results.json')
"$stamp  $verdict" | Set-Content (Join-Path $Root 'test-results\latest.txt')
Write-Host ''
Write-Host $verdict -ForegroundColor $(if ($failed.Count -eq 0) { 'Green' } else { 'Red' })
Write-Host "Report: $outDir\report.txt"
exit $failed.Count
