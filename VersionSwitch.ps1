[CmdletBinding()]
param([ValidateSet('Check','Backup','Upgrade','Rollback','Managed','Menu')][string]$Action='Check')
$ErrorActionPreference='Stop'
$package=$PSScriptRoot
$backupRoot=Join-Path $env:LOCALAPPDATA 'LumiBarBackups'
$versionsRoot=Join-Path $env:LOCALAPPDATA 'Programs\LumiBar\versions'
$dataRoot=Join-Path $env:LOCALAPPDATA 'LumiBar'
$runKey='HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$session=(Get-Process -Id $PID).SessionId

function Get-LumiDigest([string]$File){
    $sha=[Security.Cryptography.SHA256]::Create()
    $stream=[IO.File]::OpenRead($File)
    try {[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')}
    finally {$stream.Dispose();$sha.Dispose()}
}
function Get-LumiProcess([string]$Name='LumiBar'){
    Get-Process -Name $Name -ErrorAction SilentlyContinue | Where-Object {$_.SessionId -eq $session}
}
function Get-LumiBuild([string]$Folder){
    if($Folder -notmatch '^[a-zA-Z]:\\'){throw '仅支持本地磁盘目录。'}
    $dir=(Get-Item -LiteralPath $Folder).FullName
    $exe=Join-Path $dir 'LumiBar.exe'
    $info=(Get-Item -LiteralPath $exe).VersionInfo
    if($info.ProductName -ne 'LumiBar' -or $info.OriginalFilename -ne 'LumiBar.exe' -or
       $info.FileVersion -notmatch '^\d+\.\d+\.\d+$'){throw "无法识别版本 $exe"}
    $hash=foreach($name in 'LumiBar.exe','LumiBar.Taskbar.exe','LumiBar.Taskbar.dll'){
        $file=Join-Path $dir $name
        if((Get-Item -LiteralPath $file).Attributes -band [IO.FileAttributes]::ReparsePoint){throw "组件为链接 $name"}
        Get-LumiDigest $file
    }
    [pscustomobject]@{Folder=$dir;Exe=$exe;Version=$info.FileVersion;Digest=($hash -join ':')}
}
function Get-LumiPackage {
    $b=Get-LumiBuild $package
    $m=Get-Content -LiteralPath (Join-Path $package 'runtime.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if($b.Digest -cne $m.digest -or $b.Version -ne $m.version){throw '组件校验失败，请重新解压完整的本地包。'}
    $b
}
function Get-LumiCurrent {
    $procs=@(Get-LumiProcess)
    if($procs.Count -ne 1 -or !$procs[0].Path){throw '当前桌面需要有一个正在运行的 LumiBar 实例。'}
    Get-LumiBuild (Split-Path -LiteralPath $procs[0].Path)
}
function Get-LumiRun {
    $key=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\Microsoft\Windows\CurrentVersion\Run')
    if(!$key){return}
    try{
        if($key.GetValueNames() -notcontains 'LumiBar'){return}
        if($key.GetValueKind('LumiBar') -ne [Microsoft.Win32.RegistryValueKind]::String){throw '无法识别启动项类型。'}
        $line=$key.GetValue('LumiBar')
        if([string]::IsNullOrWhiteSpace($line)){throw '启动项为空，请先检查。'}
        $line
    }finally{$key.Dispose()}
}
function Open-LumiScheduler {
    $service=New-Object -ComObject Schedule.Service
    $service.Connect()
    $service
}
function Test-LumiUser([string]$Id){
    $sid=[Security.Principal.WindowsIdentity]::GetCurrent().User
    if($Id -eq $sid.Value){return $true}
    if(!$Id){return $false}
    ([Security.Principal.NTAccount]::new($Id)).Translate([Security.Principal.SecurityIdentifier]) -eq $sid
}
function Get-LumiTask {
    $folder=(Open-LumiScheduler).GetFolder('\')
    try {$task=$folder.GetTask('LumiBarLogon')}
    catch {
        if($_.Exception.GetBaseException().HResult -eq -2147024894){return} # ERROR_FILE_NOT_FOUND
        throw
    }
    $d=$task.Definition
    $s=$d.Settings
    if($d.Actions.Count -ne 1 -or $d.Triggers.Count -ne 1){throw '无法识别登录任务。'}
    $a=$d.Actions.Item(1)
    $t=$d.Triggers.Item(1)
    if($a.Type -ne 0 -or !$a.Path -or $a.Arguments -or
       $a.WorkingDirectory -ne [IO.Path]::GetDirectoryName($a.Path) -or
       $t.Type -ne 9 -or !$t.Enabled -or ($t.Delay -and $t.Delay -ne 'PT0S') -or
       !(Test-LumiUser $t.UserId) -or !(Test-LumiUser $d.Principal.UserId) -or
       $d.Principal.LogonType -ne 3 -or $d.Principal.RunLevel -ne 0 -or !$task.Enabled -or
       $s.MultipleInstances -ne 2 -or $s.DisallowStartIfOnBatteries -or
       $s.StopIfGoingOnBatteries -or $s.ExecutionTimeLimit -ne 'PT0S'){
        throw '无法识别登录任务，已保留原设置。'
    }
    $a.Path
}
function Write-LumiTask($Expected,$Path){
    $service=Open-LumiScheduler
    $folder=$service.GetFolder('\')
    if($Path){
        $sid=[Security.Principal.WindowsIdentity]::GetCurrent().User.Value
        $d=$service.NewTask(0)
        $d.Principal.UserId=$sid
        $d.Principal.LogonType=3
        $d.Principal.RunLevel=0
        $d.Settings.MultipleInstances=2
        $d.Settings.DisallowStartIfOnBatteries=$false
        $d.Settings.StopIfGoingOnBatteries=$false
        $d.Settings.ExecutionTimeLimit='PT0S'
        $t=$d.Triggers.Create(9)
        $t.UserId=$sid
        $t.Delay='PT0S'
        $a=$d.Actions.Create(0)
        $a.Path=$Path
        $a.WorkingDirectory=[IO.Path]::GetDirectoryName($Path)
    }
    if((Get-LumiTask) -ne $Expected){throw '登录任务刚刚发生变化，已保留。'}
    if(!$Path){$folder.DeleteTask('LumiBarLogon',0);return}
    $mode=if($Expected){4}else{2} # UPDATE or CREATE, never blindly upsert
    [void]$folder.RegisterTaskDefinition('LumiBarLogon',$d,$mode,$sid,$null,3,$null)
}
function Write-LumiRun($Expected,$Command){
    if((Get-LumiRun) -ne $Expected){throw '启动路径刚刚发生变化，已保留。'}
    if($Command){
        if(!(Test-Path -LiteralPath $runKey)){[void](New-Item -Path $runKey)}
        Set-ItemProperty -LiteralPath $runKey -Name LumiBar -Value $Command
    }else{Remove-ItemProperty -LiteralPath $runKey -Name LumiBar}
}
function Get-LumiStartup {
    [pscustomobject]@{Run=Get-LumiRun;Task=Get-LumiTask}
}
function Test-LumiStartup($Entry,$Build){
    (!$Entry.Run -or $Entry.Run -eq ('"'+$Build.Exe+'"')) -and (!$Entry.Task -or $Entry.Task -eq $Build.Exe)
}
function Set-LumiStartup($Before,$After){
    $current=Get-LumiStartup
    if($current.Run -ne $Before.Run -or $current.Task -ne $Before.Task){throw '启动路径刚刚发生变化，已保留。'}
    # Verify the destination before retiring the old mechanism. On failure,
    # compensate only values that still match what this switch attempted.
    try {
        foreach($kind in 'Task','Run'){
            if(!$After.$kind -or $After.$kind -eq $Before.$kind){continue}
            if($kind -eq 'Task'){Write-LumiTask $Before.Task $After.Task}
            else{Write-LumiRun $Before.Run $After.Run}
            if((Get-LumiStartup).$kind -ne $After.$kind){throw '启动路径写入验证失败。'}
        }
        if(!$After.Run -and $Before.Run){Write-LumiRun $Before.Run $null}
        if(!$After.Task -and $Before.Task){Write-LumiTask $Before.Task $null}
        $current=Get-LumiStartup
        if($current.Run -ne $After.Run -or $current.Task -ne $After.Task){throw '启动路径写入验证失败。'}
    } catch {
        $current=Get-LumiStartup
        if($current.Task -eq $After.Task -and $current.Task -ne $Before.Task){Write-LumiTask $current.Task $Before.Task}
        if($current.Run -eq $After.Run -and $current.Run -ne $Before.Run){Write-LumiRun $current.Run $Before.Run}
        throw
    }
}
function Show-LumiStartup($Current){
    $entry=Get-LumiStartup
    $state=if(!(Test-LumiStartup $entry $Current)){'指向其他命令，切换前请核对'}
           elseif($entry.Task -and $entry.Run){'计划任务和 Run 均已登记'}
           elseif($entry.Task){'已登记当前路径（登录计划任务）'}
           elseif($entry.Run){'已登记当前路径（Run）'}else{'未登记'}
    Write-Host "登录启动  $state"
    if($entry.Task){Write-Host "LumiBarLogon  $($entry.Task)"}
    if($entry.Run){Write-Host "Run  $($entry.Run)"}
    Write-Host "运行目录  $($Current.Folder)"
    Write-Host "固定版本目录  $versionsRoot"
}
function Copy-LumiManaged($Build){
    # Only ship known package files. Do not collect logs, device reports or user files.
    $required=@('LumiBar.exe','LumiBar.Taskbar.exe','LumiBar.Taskbar.dll','VersionSwitch.ps1','版本管理.cmd',
                'runtime.json','README.md','LICENSE','NOTICE.md')
    $optional=@('InterfaceCheck.exe','RedmiCheck.exe','RedmiCheck.ps1','Redmi诊断.cmd','充电诊断.cmd',
                'DeviceCheck.ps1','LumiBar-视觉规范.md','LumiBar-preview.html','docs\Redmi.md','docs\Devices.md')
    $files=$required+@($optional | Where-Object {Test-Path -LiteralPath (Join-Path $Build.Folder $_) -PathType Leaf})
    $dest=Join-Path $versionsRoot $Build.Version
    if((Join-Path $dest 'LumiBar.Taskbar.dll').Length -ge 260){throw '固定目录路径过长。'}
    $digests=@{}
    foreach($name in $files){
        $file=Get-Item -LiteralPath (Join-Path $Build.Folder $name)
        if($file.Attributes -band [IO.FileAttributes]::ReparsePoint){throw "不复制链接 $name"}
        $digests[$name]=Get-LumiDigest $file.FullName
    }
    [void][IO.Directory]::CreateDirectory($versionsRoot)
    $exists=Test-Path -LiteralPath $dest
    $stage=if($exists){$dest}else{Join-Path $versionsRoot ('.staging-'+[guid]::NewGuid().ToString('N'))}
    if(!$exists){[void][IO.Directory]::CreateDirectory($stage)}
    if((Get-Item -Force -LiteralPath $stage).Attributes -band [IO.FileAttributes]::ReparsePoint){throw '目标目录是链接，未操作。'}
    foreach($name in $files){
        $path=Join-Path $stage $name
        if(!$exists){
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
            [IO.File]::Copy((Join-Path $Build.Folder $name),$path)
        }
        if(((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint) -or
           (Get-LumiDigest $path) -cne $digests[$name]){throw "固定目录文件不匹配，未覆盖 $name"}
    }
    $copy=Get-LumiBuild $stage
    if($copy.Digest -cne $Build.Digest){throw '固定目录校验失败。'}
    if(!$exists){[IO.Directory]::Move($stage,$dest)}
    Get-LumiBuild $dest
}
function Save-LumiRegistry($Dir){
    if(Test-Path -LiteralPath 'HKCU:\Software\LumiBar'){
        & "$env:SystemRoot\System32\reg.exe" export 'HKCU\Software\LumiBar' (Join-Path $Dir 'settings.reg') /y | Out-Null
        if($LASTEXITCODE){throw '无法导出设置。'}
    }
}
function Save-LumiBackup($From,$To){
    $id=(Get-Date -Format 'yyyyMMdd-HHmmss-fff')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8)
    $dir=Join-Path $backupRoot $id
    [void][IO.Directory]::CreateDirectory($dir)
    Save-LumiRegistry $dir
    foreach($name in 'battery_history.tsv','charging_history.tsv','battery_health.tsv','autodetect2.tsv'){
        $source=Join-Path $dataRoot $name
        if(Test-Path -LiteralPath $source -PathType Leaf){
            $dest=Join-Path $dir $name
            [IO.File]::Copy($source,$dest)
            if((Get-LumiDigest $source) -ne (Get-LumiDigest $dest)){throw "备份校验失败 $name"}
        }
    }
    [pscustomobject]@{Source=$From;Target=$To;Startup=(Get-LumiStartup)} | ConvertTo-Json -Depth 4 |
        Set-Content -LiteralPath (Join-Path $dir 'switch.json') -Encoding UTF8
    $dir
}
function Get-LumiPrevious($Current){
    if(Test-Path -LiteralPath $backupRoot){
        foreach($dir in (Get-ChildItem -LiteralPath $backupRoot -Directory | Sort-Object Name -Descending)){
            if(!(Test-Path -LiteralPath (Join-Path $dir.FullName 'upgraded.ok'))){continue}
            $e=Get-Content -LiteralPath (Join-Path $dir.FullName 'switch.json') -Raw -Encoding UTF8 | ConvertFrom-Json
            if($e.Target.Exe -ne $Current.Exe -or $e.Target.Digest -ne $Current.Digest){continue}
            $old=Get-LumiBuild $e.Source.Folder
            if($e.Source.Digest -cne $old.Digest -or [version]$old.Version -ge [version]$Current.Version){throw '旧版文件已改变，已取消回退。'}
            return $old
        }
    }
    throw '没有匹配此版本的成功升级记录。'
}
function Test-LumiTransfer($From,$To){
    if([version]$From.Version -lt [version]'0.6.1' -or [version]$To.Version -lt [version]'0.6.1'){return $false}
    $a=$From.Digest.Split(':')
    $b=$To.Digest.Split(':')
    return ($a.Count -eq 3 -and $b.Count -eq 3 -and $a[1] -ceq $b[1] -and $a[2] -ceq $b[2])
}
function Stop-LumiBuild($Build,[bool]$Transfer=$false){
    if((Get-LumiCurrent).Exe -ne $Build.Exe){throw '运行中的版本已变化。'}
    $q=Start-Process -FilePath $Build.Exe -ArgumentList '--quit' -WindowStyle Hidden -PassThru
    if(!$q.WaitForExit(32000) -or $q.ExitCode -ne 0){throw '程序未正常退出。'}
    for($i=0;$i -lt 40;$i++){
        if(!(Get-LumiProcess) -and ($Transfer -or !(Get-LumiProcess 'LumiBar.Taskbar'))){return}
        Start-Sleep -Milliseconds 250
    }
    throw '旧版或控制器仍在退出，未强制关闭。'
}
function Start-LumiBuild($Build){
    if((Get-LumiBuild $Build.Folder).Digest -cne $Build.Digest){throw '启动前校验失败。'}
    if(Get-LumiProcess){throw '另一个实例已启动。'}
    $p=Start-Process -FilePath $Build.Exe -WorkingDirectory $Build.Folder -WindowStyle Hidden -PassThru
    for($i=0;$i -lt 40;$i++){
        Start-Sleep -Milliseconds 250
        if($p.HasExited){throw "启动失败，退出码 $($p.ExitCode)"}
        if($i -ge 11 -and [LumiSwitchWindow]::Ready($p.Id)){return}
    }
    throw '主窗口未能在规定时间内响应。'
}
function Invoke-LumiChange($From,$To,[bool]$Rollback){
    if($From.Exe -eq $To.Exe){throw '请解压到独立的新目录。'}
    if(!$Rollback -and [version]$To.Version -le [version]$From.Version){throw '升级目标必须比运行版更新。'}
    $startup=Get-LumiStartup
    if(!(Test-LumiStartup $startup $From)){throw '检测到其他启动路径，已保留原状。'}
    $next=[pscustomobject]@{Run=$null;Task=$null}
    $changed=$false
    if($startup.Run -or $startup.Task){
        if(($To.Exe.Length+2) -gt 260){throw '启动路径过长，请使用较短的目录。'}
        if([version]$To.Version -ge [version]'0.7.7'){$next.Task=$To.Exe}
        else{$next.Run='"'+$To.Exe+'"'}
    }
    $marker='RedmiFD2D.enabled'
    $fromFlag=Test-Path -LiteralPath (Join-Path $From.Folder $marker)
    $flag=Join-Path $To.Folder $marker
    if(!$fromFlag -and (Test-Path -LiteralPath $flag)){throw '目标目录单独启用了 Redmi 查询，请先核对该目录。'}
    $madeFlag=$false
    $starting=$false
    $signal=$null
    if(Test-LumiTransfer $From $To){
        $signal=[Threading.EventWaitHandle]::new($true,[Threading.EventResetMode]::ManualReset,'Local\LumiBar.Switch.v1')
        [void]$signal.Set()
    }
    try {
        Stop-LumiBuild $From ($null -ne $signal)
        $dir=Save-LumiBackup $From $To
        Write-Host "本次备份  $dir"
        if($fromFlag -and !(Test-Path -LiteralPath $flag)){
            [IO.File]::Open($flag,[IO.FileMode]::CreateNew).Dispose()
            $madeFlag=$true
        }
        $starting=$true
        Start-LumiBuild $To
        Set-LumiStartup $startup $next
        $changed=$true
        $receipt=if($Rollback){'rollback.ok'}else{'upgraded.ok'}
        Set-Content -LiteralPath (Join-Path $dir $receipt) -Value $To.Version -Encoding ASCII
    } catch {
        $failure=$_.Exception.Message
        $running=@(Get-LumiProcess)
        if($starting -and $running.Count -eq 1 -and $running[0].Path -eq $To.Exe){Stop-LumiBuild $To ($null -ne $signal)}
        if($madeFlag -and !(Get-LumiProcess) -and (Get-Item -LiteralPath $flag).Length -eq 0){Remove-Item -LiteralPath $flag}
        if(!(Get-LumiProcess)){Start-LumiBuild $From}
        if($changed){Set-LumiStartup $next $startup}
        throw "切换未完成，$failure"
    } finally {
        if($signal){[void]$signal.Reset();$signal.Dispose()}
    }
    Write-Host "已切换到 $($To.Version)，保留最新历史。"
}
function Show-LumiStyle {
    try {
        $report=(& (Join-Path $package 'LumiBar.exe') --taskbar-check | Out-String) | ConvertFrom-Json
        $labels=@{active='已生效';partial='部分生效';inactive='未运行';pending='等待生效';paused='已暂停';failed='未生效';stale='控制器未响应'}
        $label=$labels[$report.style.state]
        if(!$label){$label='状态未知'}
        Write-Host "任务栏状态  $label    透明背景 $($report.style.fills)    白色前景 $($report.style.white)"
        if($report.style.state -ne 'active'){Write-Host '请在任务栏显示设置中核对样式，程序不会重启资源管理器。'}
    } catch {Write-Warning '暂时无法读取任务栏状态。'}
}
function Initialize-LumiWindow {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class LumiSwitchWindow {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr w,uint msg,UIntPtr a,IntPtr b,uint flags,uint ms,out UIntPtr result);
    public static bool Ready(int process) {
        var w=FindWindow("LumiBarWnd",null);
        uint pid; UIntPtr result;
        return w!=IntPtr.Zero && GetWindowThreadProcessId(w,out pid)!=0 && pid==process &&
            SendMessageTimeout(w,0,UIntPtr.Zero,IntPtr.Zero,2,250,out result)!=IntPtr.Zero;
    }
}
"@
}
if($MyInvocation.InvocationName -eq '.'){return}
$mutex=New-Object Threading.Mutex($false,'Local\LumiBar.VersionSwitch')
$held=$false
try {
    try {$held=$mutex.WaitOne(0)} catch [Threading.AbandonedMutexException] {$held=$true}
    if(!$held){throw '已有版本管理工具在运行。'}
    $target=Get-LumiPackage
    $current=Get-LumiCurrent
    Write-Host "当前运行 $($current.Version)    本地包 $($target.Version)"
    if($Action -eq 'Menu'){
        Write-Host '1  仅检查    2  备份配置和历史    3  从解压目录升级    4  回退上一版'
        Write-Host '5  复制到固定版本目录并升级（不自动开启登录启动）'
        $answer=Read-Host '请选择，直接回车退出'
        if($answer -notmatch '^[1-5]$'){return}
        $Action=@('Check','Backup','Upgrade','Rollback','Managed')[[int]$answer-1]
    }
    if($Action -eq 'Check'){Show-LumiStartup $current;Show-LumiStyle;return}
    if($Action -eq 'Backup'){Write-Host "备份位置  $(Save-LumiBackup $current $null)";return}
    $rollback=$Action -eq 'Rollback'
    if($rollback){$target=Get-LumiPrevious $current}
    $managed=$Action -eq 'Managed'
    $location=if($managed){Join-Path $versionsRoot $target.Version}else{$target.Folder}
    if(!$rollback -and [version]$target.Version -le [version]$current.Version){throw '请使用更新的版本包。'}
    Write-Host "将关闭当前程序并切换到 $($target.Version)  $location"
    if((Read-Host '确认切换请输入 Y') -ne 'Y'){return}
    Initialize-LumiWindow
    if($managed){$target=Copy-LumiManaged $target}
    Invoke-LumiChange $current $target $rollback
    Show-LumiStyle
} finally {
    if($held){$mutex.ReleaseMutex()}
    $mutex.Dispose()
}
