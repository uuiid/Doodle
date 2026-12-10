# copy_packs.ps1 — 逐文件复制 pack/idx/rev，避开 cp glob 的 "File name too long"
# 用法: pwsh -NoProfile -ExecutionPolicy Bypass -File copy_packs.ps1
$src = "E:\UnrealEngine\.git\objects\pack"
$dst = "E:\UnrealEngine.git\objects\pack"

if (-not (Test-Path $dst)) { New-Item -ItemType Directory -Path $dst | Out-Null }

$files = Get-ChildItem -Path $src -File | Where-Object { $_.Extension -in '.pack', '.idx', '.rev' }
Write-Host ("待复制 {0} 个文件" -f $files.Count)

$i = 0
$failed = 0
foreach ($f in $files) {
    $i++
    try {
        Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $dst $f.Name) -Force
    } catch {
        $failed++
        Write-Host ("FAILED {0}: {1}" -f $f.Name, $_.Exception.Message)
    }
    if ($i % 50 -eq 0) { Write-Host ("进度 {0}/{1}" -f $i, $files.Count) }
}

Write-Host ("完成 {0} 个，失败 {1}" -f ($i - $failed), $failed)
exit $(if ($failed -eq 0) { 0 } else { 1 })
