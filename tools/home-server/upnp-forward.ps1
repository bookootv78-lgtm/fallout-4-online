# Asks the router (UPnP IGD) to forward port 7779 to this PC: UDP for the game, TCP for the web port (status page and
# crash reports, F4MPServer --web-port). No admin needed. Logs to upnp-result.txt.
param([int]$Port = 7779, [string[]]$Protocols = @("UDP", "TCP"))
$ErrorActionPreference = "Continue"
$log = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "..\upnp-result.txt"
function Log($m) { Write-Host $m; Add-Content -Path $log -Value $m }
Set-Content -Path $log -Value ("UPnP run " + (Get-Date))
$ip = (Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -ne $null -and $_.NetAdapter.Status -eq "Up" } | Select-Object -First 1)
$local = $ip.IPv4Address.IPAddress; $gw = $ip.IPv4DefaultGateway.NextHop
Log "Local IP $local, gateway $gw"
$targets = @("urn:schemas-upnp-org:service:WANIPConnection:2","urn:schemas-upnp-org:service:WANIPConnection:1","urn:schemas-upnp-org:service:WANPPPConnection:1","urn:schemas-upnp-org:device:InternetGatewayDevice:1","ssdp:all")
$locations = @{}
foreach ($st in $targets) {
  $u = New-Object System.Net.Sockets.UdpClient
  $u.Client.Bind((New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Parse($local), 0)))
  $u.Client.ReceiveTimeout = 2500
  $msg = "M-SEARCH * HTTP/1.1`r`nHOST: 239.255.255.250:1900`r`nMAN: `"ssdp:discover`"`r`nMX: 2`r`nST: $st`r`n`r`n"
  $b = [Text.Encoding]::ASCII.GetBytes($msg)
  $u.Send($b, $b.Length, "239.255.255.250", 1900) | Out-Null
  $ep = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
  $deadline = (Get-Date).AddSeconds(3)
  while ((Get-Date) -lt $deadline) {
    try { $r = [Text.Encoding]::ASCII.GetString($u.Receive([ref]$ep)) } catch { break }
    if ($r -match "(?im)^LOCATION:\s*(\S+)") { $locations[$matches[1]] = $ep.Address.ToString() }
  }
  $u.Close()
}
Log ("Found " + $locations.Count + " UPnP description(s): " + ($locations.Keys -join ", "))
$done = $false
foreach ($loc in $locations.Keys) {
  try { $xml = [xml](Invoke-WebRequest -Uri $loc -UseBasicParsing -TimeoutSec 5).Content } catch { Log "  can't read $loc"; continue }
  $base = ([Uri]$loc).GetLeftPart([UriPartial]::Authority)
  $ns = New-Object Xml.XmlNamespaceManager($xml.NameTable); $ns.AddNamespace("d", "urn:schemas-upnp-org:device-1-0")
  $model = $xml.SelectSingleNode("//d:device/d:modelName", $ns); if ($model) { Log "  device: $($xml.SelectSingleNode('//d:device/d:friendlyName',$ns).InnerText) / $($model.InnerText)" }
  foreach ($svc in $xml.SelectNodes("//d:service", $ns)) {
    $type = $svc.SelectSingleNode("d:serviceType", $ns).InnerText
    if ($type -notmatch "WAN(IP|PPP)Connection") { continue }
    $ctl = $svc.SelectSingleNode("d:controlURL", $ns).InnerText
    if ($ctl -notmatch "^http") { if (-not $ctl.StartsWith("/")) { $ctl = "/" + $ctl }; $ctl = $base + $ctl }
    Log "  service $type at $ctl"
    function Soap($action, $body) {
      $env = "<?xml version=`"1.0`"?><s:Envelope xmlns:s=`"http://schemas.xmlsoap.org/soap/envelope/`" s:encodingStyle=`"http://schemas.xmlsoap.org/soap/encoding/`"><s:Body><u:$action xmlns:u=`"$type`">$body</u:$action></s:Body></s:Envelope>"
      try { (Invoke-WebRequest -Uri $ctl -Method Post -Body $env -ContentType 'text/xml; charset="utf-8"' -Headers @{ SOAPAction = "`"$type#$action`"" } -UseBasicParsing -TimeoutSec 8).Content }
      catch { "ERROR: " + $_.Exception.Message + " " + $(try { (New-Object IO.StreamReader($_.Exception.Response.GetResponseStream())).ReadToEnd() } catch { "" }) }
    }
    $ext = Soap "GetExternalIPAddress" ""
    if ($ext -match "<NewExternalIPAddress>([^<]*)<") { Log "  router's internet (WAN) address: $($matches[1])" } else { Log "  GetExternalIPAddress: $ext" }
    foreach ($proto in $Protocols) {
      Soap "DeletePortMapping" "<NewRemoteHost></NewRemoteHost><NewExternalPort>$Port</NewExternalPort><NewProtocol>$proto</NewProtocol>" | Out-Null
      $add = Soap "AddPortMapping" "<NewRemoteHost></NewRemoteHost><NewExternalPort>$Port</NewExternalPort><NewProtocol>$proto</NewProtocol><NewInternalPort>$Port</NewInternalPort><NewInternalClient>$local</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Fallout 4 Online server</NewPortMappingDescription><NewLeaseDuration>0</NewLeaseDuration>"
      if ($add -notmatch "ERROR") { Log "  FORWARD OK: $proto $Port -> $local"; $done = $true } else { Log "  AddPortMapping: $add" }
      $chk = Soap "GetSpecificPortMappingEntry" "<NewRemoteHost></NewRemoteHost><NewExternalPort>$Port</NewExternalPort><NewProtocol>$proto</NewProtocol>"
      Log "  check: $(($chk -replace '\s+',' ').Substring(0, [Math]::Min(400, $chk.Length)))"
    }
  }
}
try { Log ("Public address seen from the internet: " + (Invoke-RestMethod -Uri "https://api.ipify.org" -TimeoutSec 10)) } catch { }
if ($done) { Log "RESULT: FORWARDED" } else { Log "RESULT: NOT FORWARDED" }
