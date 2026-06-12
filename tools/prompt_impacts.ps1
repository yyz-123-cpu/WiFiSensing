param(
    [Parameter(Mandatory = $true)]
    [string]$MarkerPath,
    [int]$BaselineSeconds = 10,
    [int]$IntervalSeconds = 3,
    [int]$Repeats = 20
)

$ErrorActionPreference = "Stop"
$utf8 = [System.Text.UTF8Encoding]::new($false)

if (Test-Path -LiteralPath $MarkerPath) {
    throw "Marker output already exists: $MarkerPath"
}

function Write-Marker([string]$Action) {
    $record = [ordered]@{
        action = $Action
        host_timestamp = [DateTime]::UtcNow.ToString("yyyy-MM-ddTHH:mm:ss.fffZ")
    }
    $line = ($record | ConvertTo-Json -Compress) + [Environment]::NewLine
    [IO.File]::AppendAllText($MarkerPath, $line, $utf8)
}

Write-Marker "capture_started_empty"
Start-Sleep -Seconds $BaselineSeconds

for ($repeat = 1; $repeat -le $Repeats; $repeat++) {
    [Console]::Beep(1000, 250)
    Write-Marker "impact_${repeat}"
    Start-Sleep -Seconds $IntervalSeconds
}

1..3 | ForEach-Object {
    [Console]::Beep(1300, 180)
    Start-Sleep -Milliseconds 120
}
Write-Marker "sequence_complete"
