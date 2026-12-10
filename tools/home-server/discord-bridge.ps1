# Fallout 4 Online: posts who joins and leaves the server to a Discord channel.
# run-server.cmd starts it (hidden) beside the server. It reads the server's events.txt (--events-file) as it grows and posts
# each new line through a Discord webhook. The webhook's address goes in discord-webhook.txt in the server's folder (one line;
# in Discord: Server Settings > Integrations > Webhooks > New Webhook > Copy Webhook URL). No file, no posts: it checks again
# every minute, so the file can be added later without a restart.
param([string]$Dir = $PSScriptRoot)
$ErrorActionPreference = "Continue"
$events = Join-Path $Dir "events.txt"
$hookFile = Join-Path $Dir "discord-webhook.txt"
$log = Join-Path $Dir "discord-bridge.log"

function Say([string]$text) {
	"$(Get-Date -Format s) $text" | Out-File -FilePath $log -Append -Encoding UTF8
}

# Only what happens from now on: lines already in the file were before this start.
$offset = if (Test-Path $events) { (Get-Item $events).Length } else { 0 }
Say "started"
while ($true) {
	$hook = if (Test-Path $hookFile) { (Get-Content $hookFile -TotalCount 1).Trim() } else { "" }
	if ($hook -notmatch '^https://(discord|discordapp)\.com/api/webhooks/') {
		Start-Sleep -Seconds 60
		continue
	}
	if (Test-Path $events) {
		$length = (Get-Item $events).Length
		if ($length -lt $offset) { $offset = 0 }  # the file was started again
		if ($length -gt $offset) {
			$stream = [System.IO.File]::Open($events, 'Open', 'Read', 'ReadWrite')
			$stream.Seek($offset, 'Begin') | Out-Null
			$reader = New-Object System.IO.StreamReader($stream)
			$text = $reader.ReadToEnd()
			$reader.Close()
			$offset = $length
			$lines = @()
			foreach ($line in ($text -split "`n")) {
				# "<time> join|rejoin|leave <name> <online>/<max>"; the name may have spaces.
				if ($line.Trim() -match '^\S+ (join|rejoin|leave) (.+) (\d+)/(\d+)$') {
					$what = switch ($Matches[1]) { "join" { "joined the wasteland" } "rejoin" { "is back" } "leave" { "left" } }
					$lines += "$($Matches[2]) $what ($($Matches[3])/$($Matches[4]) online)"
				}
			}
			if ($lines.Count -gt 0) {
				$body = @{ content = ($lines -join "`n"); allowed_mentions = @{ parse = @() } } | ConvertTo-Json -Compress
				try {
					Invoke-RestMethod -Uri $hook -Method Post -ContentType "application/json; charset=utf-8" -Body ([System.Text.Encoding]::UTF8.GetBytes($body)) -TimeoutSec 15 | Out-Null
				} catch {
					Say "could not post to Discord: $($_.Exception.Message)"
				}
			}
		}
	}
	Start-Sleep -Seconds 5
}
