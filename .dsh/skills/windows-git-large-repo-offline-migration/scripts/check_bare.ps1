# check_bare.ps1 — 用工作库索引 blob 抽样，在裸库核对对象是否存在
# 口径：工作区已检出文件的 blob（git ls-files -s），而不是 ls-tree 全树
# 用法: pwsh -NoProfile -ExecutionPolicy Bypass -File check_bare.ps1
$dstRepo = "E:\UnrealEngine.git"
$srcRepo = "E:\UnrealEngine"
$step    = 136   # 224010 / 136 ≈ 1636 个抽样

Write-Host "=== 用 index 取已检出文件对应的 blob，检查裸库是否齐全"
$blobs = & git -C $srcRepo ls-files -s 2>$null | ForEach-Object { ($_ -split '\s+')[1] }
Write-Host ("索引文件数: {0}" -f $blobs.Count)

$sample = @()
for ($i = 0; $i -lt $blobs.Count; $i += $step) { $sample += $blobs[$i] }
Write-Host ("抽样数: {0}" -f $sample.Count)

$res = $sample | & git -C $dstRepo cat-file --batch-check
$present = ($res | Where-Object { $_ -notmatch 'missing' } | Measure-Object).Count
$missing = ($res | Where-Object { $_ -match 'missing' } | Measure-Object).Count
Write-Host ("present={0} missing={1}" -f $present, $missing)

Write-Host "=== 5.8 前 200 个对象存在性"
& git -C $dstRepo ls-tree -r 5.8 2>$null | Select-Object -First 200 |
    ForEach-Object { ($_ -split '\s+')[2] } | & git -C $dstRepo cat-file --batch-check |
    Where-Object { $_ -notmatch 'missing' } | Measure-Object | ForEach-Object { Write-Host ("200 中 present={0}" -f $_.Count) }

exit $(if ($missing -eq 0) { 0 } else { 1 })
