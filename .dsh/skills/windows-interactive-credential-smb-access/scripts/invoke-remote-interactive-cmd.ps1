[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$CommandText,
    [string]$ModulePath,
    [string]$ModuleFunction = 'New-ServerPSSession',
    [string]$RemoteUser = 'Administrator',
    [ValidateSet('Limited', 'Highest')]
    [string]$RunLevel = 'Limited',
    [int]$TimeoutSeconds = 60,
    [int]$MaxOutputChars = 180000
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)

if (-not $ModulePath) {
    $workspaceRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
    $ModulePath = Join-Path $workspaceRoot 'build_script\doodlepackagefun.psm1'
}

$workerTemplate = @'
$ErrorActionPreference = 'Continue'
$outPath = '__OUT_PATH__'
$maxChars = __MAX_CHARS__
$commandText = '__COMMAND__'
$result = [ordered]@{}
$result.WhoAmI = [string](whoami)
$result.SessionId = [int](Get-Process -Id $PID).SessionId
$result.CommandText = $commandText
$lines = @(& cmd.exe /d /s /c $commandText 2>&1 | ForEach-Object { [string]$_ })
$result.ExitCode = $LASTEXITCODE
$text = $lines -join [Environment]::NewLine
$result.Truncated = $false
if ($text.Length -gt $maxChars) {
    $text = $text.Substring(0, $maxChars)
    $result.Truncated = $true
}
$result.Output = $text
$result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $outPath -Encoding UTF8 -ErrorAction Stop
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
    $taskName = "DSH-Interact-Cmd-$tag"
    $remoteName = "dsh-interact-cmd-$tag.json"
    $remote = {
        param($TaskName, $OutFileName, $WorkerTemplate, $CommandText, $MaxChars, $RemoteUser, $RunLevel, $TimeoutSeconds)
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
            $worker = $worker.Replace('__COMMAND__', $CommandText.Replace("'", "''"))
            $worker = $worker.Replace('__MAX_CHARS__', [string]$MaxChars)
            $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($worker))
            $action = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Argument "-NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -EncodedCommand $encoded"
            $fullUser = if ($RemoteUser -match '\\') { $RemoteUser } else { "$env:COMPUTERNAME\$RemoteUser" }
            $principal = New-ScheduledTaskPrincipal -UserId $fullUser -LogonType Interactive -RunLevel $RunLevel
            $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Minutes 5)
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

    $raw = Invoke-Command -Session $session -ScriptBlock $remote -ArgumentList $taskName, $remoteName, $workerTemplate, $CommandText, $MaxOutputChars, $RemoteUser, $RunLevel, $TimeoutSeconds -ErrorAction Stop
    $summary.TaskState = $raw.TaskState
    $summary.LastTaskResult = $raw.LastTaskResult
    $summary.LastRunTime = $raw.LastRunTime
    $summary.TaskCreated = $raw.TaskCreated
    $summary.TaskRemoved = $raw.TaskRemoved
    if ($raw.WorkerOutput) {
        $workerResult = $raw.WorkerOutput | ConvertFrom-Json
        $summary.Ok = [bool]($raw.TaskState -eq 'Ready' -and $raw.LastTaskResult -eq 0)
        $summary.SessionId = $workerResult.SessionId
        $summary.WhoAmI = $workerResult.WhoAmI
        $summary.ExitCode = $workerResult.ExitCode
        $summary.Truncated = $workerResult.Truncated
        $summary.Output = $workerResult.Output
    }
    else {
        $summary.Ok = $false
        $summary.WorkerOutputMissing = $true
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

$json = $summary | ConvertTo-Json -Depth 8
[Console]::Out.WriteLine($json)
if (-not $summary.Ok) {
    exit 1
}
