# Use only fixtures. Replace process operations and registry access in this script scope.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\VersionSwitch.ps1')
function Assert-Lumi($Result,$Message){if(!$Result){throw $Message}}
function Expect-Failure([scriptblock]$Code,[string]$Pattern){
    try {& $Code} catch {if($_.Exception.Message -match $Pattern){return};throw}
    throw "Expected failure $Pattern"
}
$root=Join-Path $package ('build\switch-'+[guid]::NewGuid().ToString('N'))
$dataRoot=Join-Path $root 'data'
$backupRoot=Join-Path $root 'backups'
$fixtureOld=Join-Path $root '旧版 1'
$fixtureNew=Join-Path $root '新版 2'
foreach($d in $dataRoot,$fixtureOld,$fixtureNew){[void][IO.Directory]::CreateDirectory($d)}
foreach($f in 'LumiBar.exe','LumiBar.Taskbar.exe','LumiBar.Taskbar.dll'){
    foreach($d in $fixtureOld,$fixtureNew){[IO.File]::Copy((Join-Path $package $f),(Join-Path $d $f))}
}
$versionsRoot=Join-Path $root '本地程序\versions'
foreach($f in 'VersionSwitch.ps1','版本管理.cmd','README.md','LICENSE','NOTICE.md'){
    [IO.File]::Copy((Join-Path $package $f),(Join-Path $fixtureNew $f))
}
$package=$fixtureNew
$target=Get-LumiBuild $fixtureNew
$target | Select-Object version,digest | ConvertTo-Json | Set-Content (Join-Path $package 'runtime.json') -Encoding ASCII
$target=Get-LumiPackage
[IO.File]::WriteAllText((Join-Path $package 'private.tsv'),'fixture')
$copied=Copy-LumiManaged $target
Assert-Lumi ($copied.Digest -ceq $target.Digest) 'managed package'
Assert-Lumi (!(Test-Path (Join-Path $copied.Folder 'private.tsv'))) 'unexpected personal file'
Assert-Lumi ((Copy-LumiManaged $target).Folder -eq $copied.Folder) 'repeat staging'
[IO.File]::AppendAllText((Join-Path $copied.Folder 'README.md'),'changed')
Expect-Failure {Copy-LumiManaged $target} '未覆盖'
Write-Host 'Managed directory: Unicode path, integrity, safe reuse, exclusions and collision OK'
$realBuild=(Get-Command Get-LumiBuild).ScriptBlock
function Get-LumiBuild($Folder){
    $result=& $realBuild $Folder
    if($Folder -eq $fixtureOld){$result.Version='0.7.6'}
    $result
}
$source=Get-LumiBuild $fixtureOld
Assert-Lumi (!(Test-LumiTransfer ([pscustomobject]@{Version='0.5.3'}) $target)) 'legacy transfer'
$compatible=[pscustomobject]@{Version='0.6.2'; Digest=('different-main:' + ($target.Digest.Split(':')[1..2] -join ':'))}
Assert-Lumi (Test-LumiTransfer $target $compatible) 'compatible upgrade'
Assert-Lumi (Test-LumiTransfer $compatible $target) 'compatible rollback'
$compatible.Digest='new:changed:other'
Assert-Lumi (!(Test-LumiTransfer $target $compatible)) 'different components'
Write-Host 'Transfer: legacy, compatible, rollback and changed components OK'
function Test-LumiTransfer {return $false} # never signal the live controller
$script:running=$source
$script:login='"'+$source.Exe+'"'
$script:failure=''
function Get-LumiProcess {if($script:running){[pscustomobject]@{Path=$script:running.Exe}}}
$script:task=$null
function Get-LumiRun {$script:login}
function Write-LumiRun($Expected,$Command){
    Assert-Lumi ($Expected -eq $script:login) 'Run changed'
    if($script:failure -ne 'run'){$script:login=$Command}
}
# Task definitions stay in memory. Only the fake folder can receive register/delete calls.
function Open-LumiScheduler {
    $mock=[pscustomobject]@{}
    $mock | Add-Member ScriptMethod GetFolder {param($path) $this}
    $mock | Add-Member ScriptMethod NewTask {
        $service=New-Object -ComObject Schedule.Service
        $service.Connect()
        $service.NewTask(0)
    }
    $mock | Add-Member ScriptMethod GetTask {
        param($name)
        Assert-Lumi ($name -eq 'LumiBarLogon') 'task name'
        if(!$script:task){throw [IO.FileNotFoundException]::new()}
        $script:task
    }
    $mock | Add-Member ScriptMethod RegisterTaskDefinition {
        param($name,$definition,$mode,$sid,$password,$type,$acl)
        Assert-Lumi ($name -eq 'LumiBarLogon' -and $type -eq 3 -and (Test-LumiUser $sid)) 'registration'
        Assert-Lumi (($script:task -and $mode -eq 4) -or (!$script:task -and $mode -eq 2)) 'create/update'
        if($script:failure -ne 'write'){$script:task=[pscustomobject]@{Enabled=$true;Definition=$definition}}
    }
    $mock | Add-Member ScriptMethod DeleteTask {
        param($name,$flags)
        Assert-Lumi ($name -eq 'LumiBarLogon') 'delete name'
        if($script:failure -ne 'delete'){$script:task=$null}
    }
    $mock
}
function Save-LumiRegistry($Dir){
    if($script:failure -eq 'backup'){throw 'backup error'}
    [IO.File]::WriteAllText((Join-Path $Dir 'settings.reg'),'fixture')
}
function Stop-LumiBuild($Build){
    Assert-Lumi ($script:running.Exe -eq $Build.Exe) 'wrong process'
    $script:running=$null
}
function Start-LumiBuild($Build){
    $script:running=$Build
    if($script:failure -eq 'start' -and $Build.Exe -eq $target.Exe){throw 'start error'}
}
$history=Join-Path $dataRoot 'battery_history.tsv'
[IO.File]::WriteAllText($history,'sample1')
[IO.File]::WriteAllText((Join-Path $dataRoot 'battery_health.tsv'),'')
[IO.File]::WriteAllText((Join-Path $fixtureOld 'RedmiFD2D.enabled'),'')
$script:failure='write'
Expect-Failure {Invoke-LumiChange $source $target $false} '写入验证失败'
Assert-Lumi ($script:running.Exe -eq $source.Exe -and $script:login -eq ('"'+$source.Exe+'"')) 'startup recovery'
$script:failure='run'
Expect-Failure {Invoke-LumiChange $source $target $false} '写入验证失败'
Assert-Lumi (!$script:task -and $script:login -eq ('"'+$source.Exe+'"')) 'undo migration'
$script:failure='backup'
Expect-Failure {Invoke-LumiChange $source $target $false} 'backup error'
Assert-Lumi ($script:running.Exe -eq $source.Exe) 'old process not recovered'
$script:failure='start'
Expect-Failure {Invoke-LumiChange $source $target $false} 'start error'
Assert-Lumi ($script:running.Exe -eq $source.Exe) 'launch recovery'
Assert-Lumi (!(Test-Path (Join-Path $fixtureNew 'RedmiFD2D.enabled'))) 'marker cleanup'
Expect-Failure {Get-LumiPrevious $target} '没有匹配'
$script:failure=''
Invoke-LumiChange $source $target $false
Assert-Lumi (!$script:login -and (Get-LumiTask) -eq $target.Exe) 'migration'
$future=$copied.PSObject.Copy()
$future.Version=('{0}.0.0' -f (([version]$target.Version).Major + 1))
Invoke-LumiChange $target $future $false
Assert-Lumi (!$script:login -and (Get-LumiTask) -eq $future.Exe) 'modern upgrade'
Invoke-LumiChange $future $target $true
Assert-Lumi (!$script:login -and (Get-LumiTask) -eq $target.Exe) 'modern rollback'
$before=Get-LumiStartup
$nextTask=[pscustomobject]@{Run=$null;Task=$source.Exe}
Set-LumiStartup $before $nextTask
Assert-Lumi ((Get-LumiTask) -eq $source.Exe -and !$script:login) 'task update'
Expect-Failure {Invoke-LumiChange $target $source $true} '启动路径'
Set-LumiStartup $nextTask $before
$script:task.Definition.Actions.Item(1).Arguments='--demo'
Expect-Failure {Invoke-LumiChange $target $source $true} '无法识别'
$script:task.Definition.Actions.Item(1).Arguments=''
$script:failure='delete'
Expect-Failure {Invoke-LumiChange $target $source $true} '写入验证失败'
Assert-Lumi (!$script:login -and (Get-LumiTask) -eq $target.Exe) 'undo rollback'
$script:failure=''
Assert-Lumi (Test-Path (Join-Path $fixtureNew 'RedmiFD2D.enabled')) 'marker transfer'
[IO.File]::AppendAllText($history,'sample2')
$previous=Get-LumiPrevious $target
Invoke-LumiChange $target $previous $true
Assert-Lumi ($script:running.Exe -eq $source.Exe -and $script:login -eq ('"'+$source.Exe+'"')) 'rollback'
Assert-Lumi (!$script:task) 'task left after rollback'
Assert-Lumi ([IO.File]::ReadAllText($history) -eq 'sample1sample2') 'lost history'
$script:login=$null
Invoke-LumiChange $source $target $false
Assert-Lumi (!$script:login -and !$script:task) 'unexpected login'
$script:login='another'
Expect-Failure {Invoke-LumiChange $target $previous $true} '启动路径'
$script:login=$null
Expect-Failure {Invoke-LumiChange $target $target $false} '独立'
[IO.File]::AppendAllText((Join-Path $fixtureOld 'LumiBar.Taskbar.dll'),'x')
Expect-Failure {Get-LumiPrevious $target} '已改变'
[IO.File]::AppendAllText((Join-Path $fixtureNew 'LumiBar.exe'),'x')
Expect-Failure {Get-LumiPackage} '校验失败'
Write-Host 'Switch tests OK: backup failure, launch failure, rollback, login, history, marker and tamper checks'
