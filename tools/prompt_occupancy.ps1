param(
    [Parameter(Mandatory = $true)]
    [string]$MarkerPath,
    [int]$BaselineSeconds = 5,
    [int]$HoldSeconds = 10,
    [int]$Cycles = 3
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

Write-Marker "capture_started_outside"
Start-Sleep -Seconds $BaselineSeconds

for ($cycle = 1; $cycle -le $Cycles; $cycle++) {
    [Console]::Beep(1000, 300)
    Write-Marker "cycle_${cycle}_in"
    Start-Sleep -Seconds $HoldSeconds

    [Console]::Beep(1000, 300)
    Write-Marker "cycle_${cycle}_out"
    Start-Sleep -Seconds $HoldSeconds
}

1..3 | ForEach-Object {
    [Console]::Beep(1300, 180)
    Start-Sleep -Milliseconds 120
}
Write-Marker "sequence_complete"
