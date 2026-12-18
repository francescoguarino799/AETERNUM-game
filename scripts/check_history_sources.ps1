# Checks every Wikipedia article cited by data/history/1444 against the public
# MediaWiki API and records what the API returned (resolved title, page id,
# latest revision id, check time) in data/history/1444/citations.json.
# Titles the API reports as missing are listed and make the script fail: a
# citation is kept only if the article really exists.
#   powershell -ExecutionPolicy Bypass -File scripts\check_history_sources.ps1 [-Titles build\history_titles.txt] [-Dataset data\history\1444]
param([string]$Titles = "build\history_titles.txt", [string]$Dataset = "data\history\1444")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$root = Split-Path -Parent $PSScriptRoot
$listPath = Join-Path $root $Titles
if (-not (Test-Path $listPath)) { throw "title list not found: $listPath (run scripts\history\run.js or aeternum_history titles first)" }
$wanted = Get-Content $listPath -Encoding UTF8 | Where-Object { $_.Trim() -ne "" }
$headers = @{ "User-Agent" = "AeternumHistoryCheck/1.0 (local data validation script)" }
$results = [ordered]@{}
$missing = New-Object System.Collections.Generic.List[string]
$checkedAt = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")

for ($i = 0; $i -lt $wanted.Count; $i += 50) {
    $batch = $wanted[$i..([math]::Min($i + 49, $wanted.Count - 1))]
    $query = ($batch | ForEach-Object { [uri]::EscapeDataString($_) }) -join "%7C"
    $url = "https://en.wikipedia.org/w/api.php?action=query&format=json&formatversion=2&redirects=1&prop=info&titles=$query"
    # be gentle with the API: back off and retry when it asks us to slow down
    $reply = $null
    for ($attempt = 1; $null -eq $reply; $attempt++) {
        try { $reply = Invoke-RestMethod -Uri $url -Headers $headers }
        catch {
            if ($attempt -ge 6) { throw }
            Write-Output "rate limited, waiting $(15 * $attempt) s (attempt $attempt)"
            Start-Sleep -Seconds (15 * $attempt)
        }
    }
    # follow the API's own normalisation and redirect chain back to each requested title
    $map = @{}
    foreach ($t in $batch) { $map[$t] = $t }
    foreach ($step in @($reply.query.normalized) + @($reply.query.redirects)) {
        if ($null -eq $step) { continue }
        foreach ($t in $batch) { if ($map[$t] -eq $step.from) { $map[$t] = $step.to } }
    }
    $pages = @{}
    foreach ($p in $reply.query.pages) { $pages[$p.title] = $p }
    foreach ($t in $batch) {
        $p = $pages[$map[$t]]
        if ($null -eq $p -or $p.missing -or $p.invalid) {
            $missing.Add($t)
            continue
        }
        $results[$t] = [ordered]@{
            resolved_title = $p.title
            redirected = ($p.title -ne $t)
            pageid = $p.pageid
            lastrevid = $p.lastrevid
            url = "https://en.wikipedia.org/?curid=$($p.pageid)"
        }
    }
    Start-Sleep -Seconds 2
}

$doc = [ordered]@{
    schema = "aeternum-history-citations/1"
    source = "wikipedia_en"
    checked_at = $checkedAt
    method = "MediaWiki API action=query&prop=info&redirects=1; pageid and lastrevid as returned at checked_at"
    count = $results.Count
    missing = @($missing)
    articles = $results
}
$out = Join-Path (Join-Path $root $Dataset) "citations.json"
[System.IO.File]::WriteAllText($out, ($doc | ConvertTo-Json -Depth 6), (New-Object System.Text.UTF8Encoding($false)))
Write-Output "checked $($wanted.Count) titles: $($results.Count) found, $($missing.Count) missing"
if ($missing.Count -gt 0) {
    $missing | ForEach-Object { Write-Output "MISSING  $_" }
    exit 2
}
