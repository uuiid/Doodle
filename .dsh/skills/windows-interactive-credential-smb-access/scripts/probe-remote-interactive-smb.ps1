[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string[]]$Paths,
    [string]$ModulePath,
    [string]$ModuleFunction = 'New-ServerPSSession',
    [string]$RemoteUser = 'Administrator',
    [ValidateSet('Limited', 'Highest')]
    [string]$RunLevel = 'Limited',
    [string]$CredentialTarget = '',
    [int]$TimeoutSeconds = 45
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)

if (-not $ModulePath) {
    $workspaceRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
    $ModulePath = Join-Path $workspaceRoot 'build_script\doodlepackagefun.psm1'
}

$Paths = @($Paths | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$pathLiteral = '@(' + (($Paths | ForEach-Object { "'" + ($_ -replace "'", "''") + "'" }) -join ', ') + ')'

$workerTemplate = @'
$ErrorActionPreference = 'Continue'
$outPath = '__OUT_PATH__'
$paths = @(__PATHS__)
$result = [ordered]@{}
$result.WhoAmI = [string](whoami)
$result.SessionId = [int](Get-Process -Id $PID).SessionId
$result.UserProfile = [string]$env:USERPROFILE
try {
    $result.LogonId = @(& whoami.exe /logonid 2>&1 | ForEach-Object { [string]$_ })
}
catch {
    $result.LogonIdError = [string]$_.Exception.Message
}
try {
    $cmdkey = Join-Path $env:SystemRoot 'System32\cmdkey.exe'
    $rawCmdKey = @(& $cmdkey /list 2>&1 | ForEach-Object { [string]$_ })
    $targets = @($rawCmdKey | ForEach-Object {
            if ($_ -match '^\s*(?:Target|目标)\s*[:：]\s*(.+?)\s*$') { $Matches[1] }
        })
    $result.CmdKeyNone = [bool](@($rawCmdKey | Where-Object { $_ -match '\* NONE \*' }).Count)
    $result.CmdKeyEntryCount = $targets.Count
    $wanted = '__CRED_TARGET__'
    if ($wanted) {
        $result.CredentialTarget = $wanted
        $result.CredentialTargetPresent = [bool](@($targets | Where-Object { $_ -like "*$wanted*" }).Count)
    }
}
catch {
    $result.CmdKeyError = [string]$_.Exception.Message
}
try {
    $result.NetUse = @(& net.exe use 2>&1 | ForEach-Object { [string]$_ })
}
catch {
    $result.NetUseError = [string]$_.Exception.Message
}

$pathResults = @()
foreach ($p in $paths) {
    $entry = [ordered]@{ Path = $p }
    try {
        $item = Get-Item -LiteralPath $p -Force -ErrorAction Stop
        $entry.ItemExists = $true
        $entry.FullName = [string]$item.FullName
        $entry.Attributes = [string]$item.Attributes
        $entry.LinkType = [string]$item.LinkType
        $entry.Target = @($item.Target | ForEach-Object { [string]$_ })
    }
    catch {
        $entry.ItemError = [string]$_.Exception.Message
    }
    try {
        $entry.TestPath = [bool](Test-Path -LiteralPath $p -ErrorAction Stop)
    }
    catch {
        $entry.TestPathError = [string]$_.Exception.Message
    }
    try {
        $entry.PsList = @(Get-ChildItem -LiteralPath $p -Force -ErrorAction Stop | Select-Object -First 3 | ForEach-Object { [string]$_.Name })
        $entry.PsListOk = $true
    }
    catch {
        $entry.PsListOk = $false
        $entry.PsListError = [string]$_.Exception.Message
    }
    try {
        $entry.DotNetCount = @([System.IO.Directory]::GetFileSystemEntries($p)).Count
        $entry.DotNetListOk = $true
    }
    catch {
        $entry.DotNetListOk = $false
        $entry.DotNetError = [string]$_.Exception.Message
    }
    $probeFile = Join-Path $p 'desktop.ini'
    try {
        $entry.ProbeFileExists = [bool][System.IO.File]::Exists($probeFile)
        if ($entry.ProbeFileExists) {
            $stream = [System.IO.File]::Open($probeFile, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
            $entry.FileReadOk = $true
            $entry.FileLength = $stream.Length
            $stream.Close()
        }
    }
    catch {
        $entry.FileReadOk = $false
        $entry.FileReadError = [string]$_.Exception.Message
    }
    try {
        $cmdOut = @(& cmd.exe /d /c dir /b $p 2>&1 | ForEach-Object { [string]$_ })
        $entry.CmdDirExitCode = $LASTEXITCODE
        $entry.CmdDirLineCount = $cmdOut.Count
        $entry.CmdDirFirst = @($cmdOut | Select-Object -First 10)
    }
    catch {
        $entry.CmdDirError = [string]$_.Exception.Message
    }
    $pathResults += $entry
}
$result.Paths = $pathResults
$result | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $outPath -Encoding UTF8 -ErrorAction Stop
'@

$summary = [ordered]@{}
$session = $null
try {
    Import-Module $ModulePath -Force -ErrorAction Stop
    $session = & $ModuleFunction
    if (-not $session) {
        throw "Module function $ModuleFunction returned no session"
    }
    $tag = [Guid]::NewGuid().ToString('N').Substring(0, 10)
    $taskName = "DSH-Interact-Probe-$tag"
    $pathText = $pathLiteral

    $remote = {
        param($TaskName, $OutFileName, $WorkerTemplate, $PathText, $RemoteUser, $RunLevel, $CredTarget, $TimeoutSeconds)
        $ErrorActionPreference = 'Stop'
        $task = $null
        $taskCreated = $false
        $output = $null
        $lastResult = $null
        $lastRunTime = $null
        $state = ''
        $outPath = Join-Path $env:TEMP $OutFileName
        try {
            $worker = $WorkerTemplate
            $worker = $worker.Replace('__OUT_PATH__', $outPath.Replace("'", "''"))
            $worker = $worker.Replace('__PATHS__', $PathText)
            $worker = $worker.Replace('__CRED_TARGET__', $CredTarget.Replace("'", "''"))
            $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($worker))
            $action = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Argument "-NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -EncodedCommand $encoded"
            $fullUser = if ($RemoteUser -match '\\') { $RemoteUser } else { "$env:COMPUTERNAME\$RemoteUser" }
            $principal = New-ScheduledTaskPrincipal -UserId $fullUser -LogonType Interactive -RunLevel $RunLevel
            $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Minutes 2)
            $startedBefore = Get-Date
            $task = Register-ScheduledTask -TaskName $TaskName -Action $action -Principal $principal -Settings $settings -Force -ErrorAction Stop
            $taskCreated = $true
            Start-ScheduledTask -TaskName $TaskName -ErrorAction Stop
            $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
            $info = $null
            do {
                Start-Sleep -Milliseconds 300
                $task = Get-ScheduledTask -TaskName $TaskName -ErrorAction Stop
                $state = [string]$task.State
                $info = Get-ScheduledTaskInfo -TaskName $TaskName -ErrorAction Stop
                if ($state -eq 'Ready' -and $info.LastRunTime -ge $startedBefore.AddSeconds(-2)) {
                    break
                }
            } while ((Get-Date) -lt $deadline)
            $lastResult = $info.LastTaskResult
            $lastRunTime = if ($info.LastRunTime) { $info.LastRunTime.ToString('yyyy-MM-dd HH:mm:ss') } else { $null }
            if (Test-Path -LiteralPath $outPath) {
                $output = [string](Get-Content -LiteralPath $outPath -Raw -Encoding UTF8)
            }
        }
        finally {
            try {
                $t = Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue
                if ($t -and [string]$t.State -eq 'Running') {
                    Stop-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue
                }
                if ($t) {
                    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue
                }
            }
            catch {
            }
            Remove-Item -LiteralPath $outPath -Force -ErrorAction SilentlyContinue
        }
        $stillThere = $null -ne (Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue)
        return [ordered]@{
            TaskState = $state
            LastTaskResult = $lastResult
            LastRunTime = $lastRunTime
            TaskCreated = $taskCreated
            TaskRemoved = -not $stillThere
            WorkerOutput = $output
        }
    }

    $remoteName = "dsh-interact-probe-$tag.json"
    $raw = Invoke-Command -Session $session -ScriptBlock $remote -ArgumentList $taskName, $remoteName, $workerTemplate, $pathText, $RemoteUser, $RunLevel, $CredentialTarget, $TimeoutSeconds -ErrorAction Stop

    $summary.TaskState = $raw.TaskState
    $summary.LastTaskResult = $raw.LastTaskResult
    $summary.LastRunTime = $raw.LastRunTime
    $summary.TaskCreated = $raw.TaskCreated
    $summary.TaskRemoved = $raw.TaskRemoved
    if ($raw.WorkerOutput) {
        $parsed = $raw.WorkerOutput | ConvertFrom-Json
        $summary.Worker = $parsed
        $summary.Ok = (@($parsed.Paths | Where-Object { $_.CmdDirExitCode -eq 0 }).Count -eq $Paths.Count)
    }
    else {
        $summary.WorkerOutputMissing = $true
        $summary.Ok = $false
    }
}
catch {
    $summary.Ok = $false
    $summary.Error = [string]$_.Exception.Message
    $summary.ErrorType = $_.Exception.GetType().FullName
    if ($_.Exception.InnerException) {
        $summary.InnerError = [string]$_.Exception.InnerException.Message
    }
}
finally {
    if ($session) {
        Remove-PSSession -Session $session -ErrorAction SilentlyContinue
    }
}

$json = $summary | ConvertTo-Json -Depth 12
[Console]::Out.WriteLine($json)
if (-not $summary.Ok) {
    exit 1
}
