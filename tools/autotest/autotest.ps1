# Fallout 4 Online autotest: plays the real game for you and says PASS or FAIL in one line.
#
#   RUN-AUTOTEST.cmd                     (double-click; it runs this)
#   powershell -ExecutionPolicy Bypass -File autotest.ps1 [-Root <Fallout 4 Online folder>] [-NoGame] [-NoServer]
#                                         [-WorldMinutes 6] [-StaySeconds 30] [-KeepGame]
#
# What it does, about 4 to 6 minutes, nobody at the keyboard:
#   1. Preflight: the launcher, MO2, the plugin and .NET 4.8 are there, and no game is running already.
#   2. Turns on the plugin's test channel (bDevChannel in MO2\overwrite\F4SE\Plugins\F4Multiplayer.ini) for this run only,
#      and puts the file back exactly as it was at the end, whatever happens.
#   3. Starts the game the way a player does: "Fallout 4 Online.exe" (the launcher), which joins the server in server.txt.
#   4. Waits until the character is in the world, then checks, from inside the game (the channel's `online` line):
#        the launcher opened (no .NET error) and started the game; the main menu was skipped; the character is in the
#        world; the safe time (30 s unhittable) started and ended; the Pip-Boy is worn; no god mode; joined the server;
#        no fast travel on the server; the character walks when W is pressed; Tab opens and closes the Pip-Boy; the game
#        stays up for -StaySeconds; health is above zero.
#   5. Takes a screenshot, quits the game, then reads the plugin log and the crash folder: a new crash report is a FAIL.
#   6. With F4MPServer.exe and F4MPBot.exe in tests\bin (or the home-server kit), runs the server test with fake players
#      (tools\soak.ps1 -Public: loot, PvP, companions kept, rejoin after a crash, the events and companions files).
#   7. Writes test-results\<time>\report.txt, results.json and screenshot.png, and test-results\latest.txt (the one line).
#
# What it can't tell you: how the game feels, whether two real players see each other smoothly, whether a fight with a
# friend is fair. Those still need two people. It runs on this PC's own copy (the Fallout 4 Online folder) only and refuses
# any other Fallout 4 install.
param(
	[string]$Root = '',
	[switch]$NoGame,
	[switch]$NoServer,
	[int]$WorldMinutes = 6,
	[int]$StaySeconds = 30,
	[switch]$KeepGame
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
$launcherLog = Join-Path $Root 'launcher-log.txt'
$f4se = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\Fallout4\F4SE'
$pluginLog = Join-Path $f4se 'F4Multiplayer.log'
$tokenFile = Join-Path $f4se 'F4Multiplayer_dev.token'
$launchFile = Join-Path $f4se 'F4Online-launch.txt'
$stamp = $started.ToString('yyyy-MM-dd_HH-mm-ss')
$outDir = Join-Path $Root "test-results\$stamp"
New-Item -ItemType Directory -Force $outDir | Out-Null

# ---- checks ----
$results = New-Object System.Collections.Generic.List[object]
function Check([string]$name, [bool]$ok, [string]$detail = '') {
	$results.Add([pscustomobject]@{ name = $name; ok = $ok; detail = $detail })
	$mark = if ($ok) { 'PASS' } else { 'FAIL' }
	Write-Host ("  {0}  {1}{2}" -f $mark, $name, $(if ($detail) { "  ($detail)" } else { '' })) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
}
function Note([string]$text) { Write-Host "  ....  $text" -ForegroundColor DarkGray }
function Read-Text([string]$path) { if (Test-Path $path) { [IO.File]::ReadAllText($path) } else { '' } }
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
function Game-Running { [bool](Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue) }

Write-Host ''
Write-Host "Fallout 4 Online autotest  ($Root)" -ForegroundColor Cyan

$iniBefore = $null
$iniExisted = $false
$gameProc = $null
try {
	if (-not $NoGame) {
		# ---- 1. preflight ----
		Write-Host 'Preflight'
		Check 'launcher is there' (Test-Path $launcherExe) $launcherExe
		Check 'Mod Organizer 2 is there' (Test-Path (Join-Path $mo2 'ModOrganizer.exe'))
		$dllInfo = if (Test-Path $pluginDll) { $i = Get-Item $pluginDll; "$($i.Length) bytes, $($i.LastWriteTime.ToString('yyyy-MM-dd HH:mm'))" } else { 'missing' }
		Check 'plugin F4Multiplayer.dll is installed' (Test-Path $pluginDll) $dllInfo
		$net = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full' -ErrorAction SilentlyContinue).Release
		Check '.NET Framework 4.8 is installed (the launcher needs it)' ($net -ge 528040) "release $net"
		if (Game-Running) { throw 'Fallout 4 is already running: close it, then run the autotest again.' }
		if ($results | Where-Object { -not $_.ok }) { throw 'preflight failed' }

		# ---- 2. test channel on, for this run only ----
		$iniExisted = Test-Path $modIni
		$iniBefore = if ($iniExisted) { [IO.File]::ReadAllBytes($modIni) } else { $null }
		$lines = if ($iniExisted) { [Collections.Generic.List[string]]([IO.File]::ReadAllLines($modIni)) } else { New-Object Collections.Generic.List[string] }
		$set = $false
		for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match '^\s*bDevChannel\s*=') { $lines[$i] = 'bDevChannel = true'; $set = $true } }
		if (-not $set) { $lines.Add('bDevChannel = true') }
		New-Item -ItemType Directory -Force (Split-Path $modIni) | Out-Null
		[IO.File]::WriteAllLines($modIni, $lines)
		if (Test-Path $tokenFile) { Remove-Item $tokenFile -Force -ErrorAction SilentlyContinue }

		$crashBefore = @(Get-ChildItem $f4se -Filter 'F4Multiplayer-crash-*.txt' -ErrorAction SilentlyContinue | ForEach-Object Name)
		$launcherLogAt = Size-Of $launcherLog

		# ---- 3. start it like a player ----
		Write-Host 'Starting the game through the launcher'
		$launcher = Start-Process -FilePath $launcherExe -WorkingDirectory $Root -PassThru
		$opened = $false; $launcherError = ''
		for ($t = 0; $t -lt 30 -and -not $opened; $t++) {
			Start-Sleep 1
			$new = Since-Offset $launcherLog $launcherLogAt
			if ($new -match 'start v') { $opened = $true }
			if ($new -match '(?im)^.*(error|exception).*$') { $launcherError = $Matches[0].Trim() }
		}
		Check 'launcher opens (no .NET error)' ($opened -and -not $launcherError) $(if ($launcherError) { $launcherError } elseif (-not $opened) { 'no "start" line in launcher-log.txt after 30 s' } else { '' })

		$deadline = (Get-Date).AddMinutes(3)
		while (-not (Game-Running) -and (Get-Date) -lt $deadline) { Start-Sleep 2 }
		$gameProc = Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue | Select-Object -First 1
		Check 'launcher starts Fallout 4' ([bool]$gameProc) $(if (-not $gameProc) { 'no Fallout4.exe after 3 minutes' } else { '' })
		if (-not $gameProc) { throw 'the game never started' }
		$gameAt = Get-Date

		# ---- 4. wait for the world ----
		Write-Host "Waiting for the character to be in the world (up to $WorldMinutes min)"
		$deadline = $gameAt.AddMinutes($WorldMinutes)
		$status = ''
		while ((Get-Date) -lt $deadline) {
			if (-not (Game-Running)) { break }
			if (Test-Path $tokenFile) {
				$status = Dev 'status'
				if ($status -match 'ingame=true') { break }
			}
			Start-Sleep 2
		}
		$inWorld = $status -match 'ingame=true'
		$loadSeconds = [int]((Get-Date) - $gameAt).TotalSeconds
		Check 'character gets into the world' $inWorld $(if ($inWorld) { "$loadSeconds s after the game started" } elseif (-not (Game-Running)) { 'the game closed or crashed while loading' } else { "still not in the world: $status" })
		if (-not $inWorld) { throw 'not in the world' }

		$online = Dev 'online'
		$hasOnline = $online -notmatch '^error'
		if (-not $hasOnline) { Note "this plugin has no 'online' test line yet (older build): some checks read the log instead" }

		# ---- the first minute: safe time, Pip-Boy, server ----
		Write-Host 'Checking the start (safe time, Pip-Boy, server)'
		$sawGrace = $false; $graceOver = $false; $pipboy = $false; $joined = $false; $noTravel = $false; $phase = ''
		$until = (Get-Date).AddSeconds(75)
		while ((Get-Date) -lt $until -and (Game-Running)) {
			if ($hasOnline) {
				$online = Dev 'online'
				$phase = Field $online 'phase'
				if ($phase -eq 'grace' -or ((Field $online 'ghost') -eq '1' -and [int](Field $online 'graceLeft') -gt 0)) { $sawGrace = $true }
				if ($sawGrace -and $phase -ne 'grace' -and (Field $online 'ghost') -eq '0') { $graceOver = $true }
				if ((Field $online 'pipboyWorn') -eq '1') { $pipboy = $true }
				if ((Field $online 'link') -eq 'joined') { $joined = $true }
				if ((Field $online 'noTravel') -eq '1') { $noTravel = $true }
			} else {
				$log = Read-Text $pluginLog
				if ($log -match 'grace period|unhittable') { $sawGrace = $true }
				if ($log -match 'grace period over') { $graceOver = $true }
				$pipboy = (Dev 'equipped') -match '00021B3B'
				$joined = (Dev 'net') -match '(?i)joined|welcomed'
			}
			if ($graceOver -and $pipboy -and $joined -and ($noTravel -or -not $hasOnline)) { break }
			Start-Sleep 1
		}
		Check 'safe time starts (unhittable at the start)' $sawGrace
		Check 'safe time ends (can be hurt again)' $graceOver $(if (-not $graceOver) { "still: $online" } else { '' })
		Check 'Pip-Boy is worn' $pipboy
		$status = Dev 'status'
		Check 'no god mode' ($status -match 'god=false') $status
		if ($hasOnline) { Check 'not left unhittable (ghost off)' ((Field (Dev 'online') 'ghost') -eq '0') }
		Check 'joined the server' $joined $(if ($hasOnline) { "server '$(Field $online 'server')'" } else { '' })
		if ($hasOnline) { Check 'no fast travel on the server' $noTravel }
		$launchState = (Read-Text $launchFile).Trim()
		$log = Read-Text $pluginLog
		Check 'main menu skipped' ($log -notmatch 'main menu is still up after') "launch file: $launchState"

		# ---- play a little ----
		Write-Host 'Playing: walk, Pip-Boy'
		[void](Dev 'focus')
		$before = Dev 'pos'
		[void](Dev 'key 57 1500')   # W
		Start-Sleep 3
		$after = Dev 'pos'
		$moved = 0.0
		try {
			$dx = [double](Field $after 'x') - [double](Field $before 'x'); $dy = [double](Field $after 'y') - [double](Field $before 'y')
			$moved = [Math]::Sqrt($dx * $dx + $dy * $dy)
		} catch { }
		Check 'character walks with W' ($moved -gt 40) ("moved {0:N0} units" -f $moved)

		[void](Dev 'key 09 120')    # Tab: Pip-Boy up
		$open = $false
		for ($t = 0; $t -lt 8 -and -not $open; $t++) { Start-Sleep 1; $open = (Dev 'menus') -match 'open=[^ ]*PipboyMenu' }
		Check 'Tab opens the Pip-Boy' $open
		[void](Dev 'key 09 120')    # Tab again: down
		$closed = $false
		for ($t = 0; $t -lt 8 -and -not $closed; $t++) { Start-Sleep 1; $closed = (Dev 'menus') -notmatch 'open=[^ ]*PipboyMenu' }
		Check 'Tab closes the Pip-Boy' $closed
		if (-not $closed) { [void](Dev 'menu PipboyMenu hide') }

		$health = Dev 'av 00000014 000002D4'
		Check 'health above zero' (($health -as [double]) -gt 0) "health $health"

		Write-Host "Staying in the world $StaySeconds s"
		$stayEnd = (Get-Date).AddSeconds($StaySeconds)
		while ((Get-Date) -lt $stayEnd -and (Game-Running)) { Start-Sleep 2 }
		Check "game stays up in the world ($StaySeconds s)" (Game-Running)

		# ---- 5. screenshot, quit, logs ----
		try {
			Add-Type -AssemblyName System.Windows.Forms, System.Drawing
			$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
			$bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
			$g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
			$bmp.Save((Join-Path $outDir 'screenshot.png'), [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()
		} catch { Note "no screenshot: $($_.Exception.Message)" }

		if (-not $KeepGame -and (Game-Running)) {
			Write-Host 'Quitting the game'
			[void](Dev 'console qqq')
			$quitEnd = (Get-Date).AddSeconds(60)
			while ((Game-Running) -and (Get-Date) -lt $quitEnd) { Start-Sleep 2 }
			$quitOk = -not (Game-Running)
			if (-not $quitOk) { Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue | Stop-Process -Force }
			Check 'game quits cleanly' $quitOk
		}

		$crashAfter = @(Get-ChildItem $f4se -Filter 'F4Multiplayer-crash-*.txt' -ErrorAction SilentlyContinue | ForEach-Object Name)
		$newCrashes = @($crashAfter | Where-Object { $crashBefore -notcontains $_ })
		Check 'no crash report' ($newCrashes.Count -eq 0) ($newCrashes -join ', ')
		$log = Read-Text $pluginLog
		$errors = @([regex]::Matches($log, '(?m)^.*\] \[(E|C)\] .*$') | ForEach-Object { $_.Value.Trim() })
		if ($errors.Count) { Note "$($errors.Count) error line(s) in F4Multiplayer.log (first: $($errors[0]))" }
		Copy-Item $pluginLog (Join-Path $outDir 'F4Multiplayer.log') -ErrorAction SilentlyContinue
		Copy-Item $launcherLog (Join-Path $outDir 'launcher-log.txt') -ErrorAction SilentlyContinue
		foreach ($c in $newCrashes) { Copy-Item (Join-Path $f4se $c) $outDir -ErrorAction SilentlyContinue }
	}
} catch {
	Check 'run finished' $false $_.Exception.Message
} finally {
	# The ini exactly as it was, whatever happened.
	if (-not $NoGame) {
		try {
			if ($iniExisted -and $iniBefore) { [IO.File]::WriteAllBytes($modIni, $iniBefore) }
			elseif (-not $iniExisted -and (Test-Path $modIni)) { Remove-Item $modIni -Force }
		} catch { Write-Host "Could not put F4Multiplayer.ini back: $($_.Exception.Message)" -ForegroundColor Red }
		if (-not $KeepGame -and (Game-Running)) { Get-Process -Name 'Fallout4' -ErrorAction SilentlyContinue | Stop-Process -Force }
	}
}

# ---- 6. the server with fake players ----
if (-not $NoServer) {
	$soak = @((Join-Path $PSScriptRoot 'soak.ps1'), (Join-Path (Split-Path $PSScriptRoot -Parent) 'soak.ps1')) | Where-Object { Test-Path $_ } | Select-Object -First 1
	$bin = @((Join-Path $PSScriptRoot 'bin'), (Join-Path $Root 'tests\bin'), (Join-Path $Root 'home-server\kit')) |
		Where-Object { (Test-Path (Join-Path $_ 'F4MPServer.exe')) -and (Test-Path (Join-Path $_ 'F4MPBot.exe')) } | Select-Object -First 1
	if ($soak -and $bin) {
		Write-Host "Server test with fake players ($bin)"
		$shell = if (Get-Command pwsh -ErrorAction SilentlyContinue) { 'pwsh' } else { 'powershell' }
		$soakOut = & $shell -NoProfile -ExecutionPolicy Bypass -File $soak -Bin $bin -Public -Seconds 45 -Port 7861 2>&1 | Out-String
		$soakOut | Set-Content (Join-Path $outDir 'server-test.txt')
		$line = ($soakOut -split "`r?`n" | Where-Object { $_ -match 'SOAK (PASS|FAIL)' } | Select-Object -Last 1)
		Check 'server test with fake players' ($line -match 'PASS') $line
	} else {
		Note 'server test skipped: no F4MPServer.exe + F4MPBot.exe in tests\bin'
	}
}

# ---- 7. the verdict ----
$failed = @($results | Where-Object { -not $_.ok })
$minutes = [Math]::Round(((Get-Date) - $started).TotalMinutes, 1)
$verdict = if ($failed.Count -eq 0) { "PASS: all $($results.Count) checks in $minutes min" } else { "FAIL: $($failed.Count) of $($results.Count) checks failed in $minutes min - " + (($failed | ForEach-Object { $_.name }) -join '; ') }
$report = @("Fallout 4 Online autotest $stamp", $verdict, '') + ($results | ForEach-Object { "{0}  {1}{2}" -f $(if ($_.ok) { 'PASS' } else { 'FAIL' }), $_.name, $(if ($_.detail) { "  ($($_.detail))" } else { '' }) }) +
	@('', 'Not checked by a program: how it feels to play, two real players seeing each other, fair fights. Test those together.')
$report | Set-Content (Join-Path $outDir 'report.txt')
[pscustomobject]@{ when = $stamp; pass = ($failed.Count -eq 0); verdict = $verdict; checks = $results } | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $outDir 'results.json')
"$stamp  $verdict" | Set-Content (Join-Path $Root 'test-results\latest.txt')
Write-Host ''
Write-Host $verdict -ForegroundColor $(if ($failed.Count -eq 0) { 'Green' } else { 'Red' })
Write-Host "Report: $outDir\report.txt"
exit $failed.Count
