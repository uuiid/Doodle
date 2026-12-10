# sync_refs.ps1 — 只增不删地把工作库的分支与 tag 写进裸库（不用 push）
# 用法: pwsh -NoProfile -ExecutionPolicy Bypass -File sync_refs.ps1
$src = "E:\UnrealEngine"
$dst = "E:\UnrealEngine.git"

$env:GIT_NO_LAZY_FETCH = "1"

Write-Host "=== 同步分支（只新增/前移，不删除）"
$branches = & git -C $src for-each-ref --format='%(refname:short)' refs/heads
foreach ($b in $branches) {
    $sha = & git -C $src rev-parse $b
    & git -C $dst update-ref "refs/heads/$b" $sha
    Write-Host ("branch {0} -> {1} exit={2}" -f $b, $sha, $LASTEXITCODE)
}

Write-Host "=== 同步 tag（只新增，已有 tag 不覆盖删除）"
$tags = & git -C $src tag
foreach ($t in $tags) {
    $sha = & git -C $src rev-parse "$t^{commit}" 2>$null
    if (-not $sha) { $sha = & git -C $src rev-parse $t }
    & git -C $dst update-ref "refs/tags/$t" $sha
}
Write-Host ("同步 tag 数: {0}" -f $tags.Count)

Write-Host "=== 裸库现状"
& git -C $dst branch
Write-Host ("tag 数: {0}" -f (& git -C $dst tag | Measure-Object).Count)

# 绝对不要执行: git push --mirror / --prune / --force / git tag -d
