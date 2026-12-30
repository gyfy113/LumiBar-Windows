param([switch]$SelfTest,[string]$FixturePath,[switch]$ResetIkf)
$ErrorActionPreference='Stop'
$profiles=@(
 @{Name='IROK MG68 MAX';Key='personal:mg68';Ids=@('3151:5038','3151:502F')},
 @{Name='iKF-V11 MAX';Key='personal:ikf';Ids=@('0D8C:0334','379A:6600')},
 @{Name='炽壳 魔术师';Key='personal:chike';Ids=@('413D:2131','045E:028E')},
 @{Name='ROG Harpe Ace';Key='rog:1A94:ms';Ids=@('0B05:1ACE','0B05:1A94','0B05:1A92')}
)
function Get-IkfCable($history){
 if($history.Count -ne 3){return}
 $sets=@(foreach($s in $history){(@($s.Ids|Sort-Object) -join ',')})
 if($sets[0] -ne $sets[2] -or $sets[1] -ne '0D8C:0334,379A:6600'){return}
 if($sets[0] -eq '0D8C:0334'){return '379A:6600'}
 if($sets[0] -eq '379A:6600'){return '0D8C:0334'}
}
function Format-LumiHid($target,$lines){
 $entries=foreach($line in $lines){
  if($line -notmatch '^([0-9A-F]{4}:[0-9A-F]{4}),(-?\d+),([0-9A-F]{4}),([0-9A-F]{4}),(\d+),(\d+),(\d+),([01]),([01]),([01])$'){continue}
  $a=$line.Split(',')
  if($a[0] -notin $target.Ids -or $a[0] -eq '045E:028E'){continue}
  $caps=if($a[9] -eq '0'){'描述不完整'}else{
   $flags=@()
   if($a[7] -eq '1'){$flags+='电量'}
   if($a[8] -eq '1'){$flags+='充电'}
   if(!$flags.Count){'未见标准字段'}else{$flags -join '+'}
  }
  "$($a[0]) MI=$($a[1]) 页/用途=$($a[2])/$($a[3]) 输入/输出/特征=$($a[4])/$($a[5])/$($a[6]) $caps"
 }
 if(!$entries){return '未枚举到匹配的 HID 集合'}
 return ($entries -join '；')
}
# Compare ports locally. Never export the location paths or instance IDs.
function Get-ChikePort($nodes,$id){
 $matchesForId=@($nodes|Where-Object {$_.Id -eq $id})
 if($matchesForId.Count -ne 1){return}
 try{
  $paths=(Get-PnpDeviceProperty -InstanceId $matchesForId[0].Instance -KeyName DEVPKEY_Device_LocationPaths -ErrorAction Stop).Data
  if($paths){return @($paths)[0]}
 }catch{return}
}
function Test-ChikeTransition($steps){
 if($steps.Count -ne 3){return $false}
 $a,$b,$c=$steps
 if(!$a.Port -or !$b.Port -or $a.Port -eq $b.Port -or $a.Port -ne $c.Port -or
    $b.UpdatePort -ne $a.Port -or $a.UpdatePort -or $c.UpdatePort){return $false}
 foreach($step in $steps){
  if(@($step.Ids|Where-Object {$_ -eq '413D:2131'}).Count -ne 1 -or
    !($step.Hid -match '^413D:2131,1,FF10,0001,64,64,0,') -or
    !($step.Hid -match '^413D:2131,-1,0001,0005,')){return $false}
 }
 return (($a.Hid -match '^413D:2131,2,0001,0006,') -and
         !($b.Hid -match '^413D:2131,2,') -and ($c.Hid -match '^413D:2131,2,0001,0006,'))
}
function Get-LumiPattern($target,$history){
 if($history.Count -ne 3){return '未完成三步对照'}
 $parts=foreach($id in $target.Ids){
  $n=@(foreach($step in $history){@($step.Ids|Where-Object {$_ -eq $id}).Count})
  if(($n|Measure-Object -Sum).Sum -eq 0){continue}
  $hint=if($id -eq '413D:2131' -and (Test-ChikeTransition $history)){'接收器 → USB 直连 → 接收器，充电状态需另行确认'}
   elseif($id -eq '045E:028E'){'通用 Xbox，不能确认归属'}
   elseif($n[0] -ne $n[2]){'拔线后未还原，待重测'}
   elseif($n[1] -gt $n[0]){'随插线新增，待确认'}
   elseif($n[1] -lt $n[0]){'插线时减少，待确认'}
   else{'三步数量不变'}
  "$id [$($n -join '/')] $hint"
 }
 if(!$parts){return '三个阶段都没有匹配的 USB 设备'}
 return ($parts -join '；')
}

function Format-LumiSource($item){
 if(!$item.connected){$value='离线'}
 elseif($item.asleep){$value='休眠'}
 elseif(!$item.live){$value='未上报电量'}
 elseif($item.levelText){$value='档位 '+$item.levelText}
 elseif($null -ne $item.percent){$value=[string]$item.percent+'%'}
 else{$value='未知'}
 if($item.full){$value+=' 已充满'}elseif($item.charging){$value+=' 充电中'}
 "第$($item.pass)次 $($item.via) $value"
}
function Get-LumiReportRow($deviceProfile,$phase,$snapshot,$ids,$fresh){
 $items=@($snapshot.devices|Where-Object {$_.key -eq $deviceProfile.Key -or
  ($deviceProfile.Key -eq 'personal:ikf' -and $_.key -in @('personal:ikf:0D8C:0334','personal:ikf:379A:6600'))})
 if($deviceProfile.Key -eq 'personal:ikf' -and $items.Count -gt 1){
  $live=@($items|Where-Object {$_.connected -and !$_.asleep -and $_.live})
  if($live.Count -eq 1){$items=$live}
 }
 $reading='无有效读数'
 $power='未知'
 $source='未知'
 if(!$fresh){$reading='未收到新快照'}
 elseif($items.Count -gt 1 -and $deviceProfile.Key -eq 'personal:ikf'){$reading='多路接口，见各接口上报';$source='未合并'}
 elseif($items.Count -gt 1){$reading='检测到重复设备'}
 elseif($items.Count -eq 1){
  $d=$items[0]
  $source=$d.via
  if(!$d.connected){$reading='离线'}
  elseif($d.asleep){$reading='休眠'}
  elseif($d.live){
   if($d.levelText){$reading='档位 '+$d.levelText}
   elseif($null -ne $d.percent -and $d.percent -ge 0 -and $d.percent -le 100){$reading=[string]$d.percent+'%'}
   if($d.full){$power='已充满'}elseif($d.charging){$power='报告充电中'}else{$power='未报告充电'}
  }
 }
 $parts=@()
 if($fresh){$parts=@($snapshot.sources|Where-Object {$_}|ForEach-Object {Format-LumiSource $_})}
 $recognized=@($deviceProfile.Ids|Where-Object {$_ -in $ids})
 $absent=@($recognized|Where-Object {$id=$_;!($parts|Where-Object {$_.Contains($id)})})
 [pscustomobject]@{
  时间=(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
  设备=$deviceProfile.Name
  阶段=$phase
  候选接口=($recognized -join ', ')
  各接口上报=($parts -join '；')
  本次没有对应读数的候选接口=$(if($fresh){$absent -join ', '}else{'未确认'})
  读取来源=$source
  电量=$reading
  充电状态=$power
 }
}
function Test-LumiResponse($response,$expectedTicket,$expectedProfile){
 return ($response.ticket -eq $expectedTicket -and $response.profile -eq [int]$expectedProfile)
}
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class LumiRefresh {
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
 [DllImport("user32.dll",ExactSpelling=true)] public static extern IntPtr SendMessageTimeoutW(IntPtr h,uint m,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);
}
"@
if($SelfTest){
 $d=@{key='personal:chike';connected=$true;asleep=$false;live=$true;percent=60;levelText='Medium';via='XInput';charging=$false}
 $sample=@{devices=@($d,@{key='bt:private';name='private'})}
 $r=Get-LumiReportRow $profiles[2] '无线' $sample @('413D:2131','1234:ABCD') $true
 if($r.电量 -ne '档位 Medium' -or $r.候选接口 -ne '413D:2131' -or ($r|ConvertTo-Json) -match 'private|60%'){throw '档位测试失败'}
 $d4=@{key='personal:chike';connected=$true;asleep=$false;live=$true;percent=$null;levelText='4/4';via='KeyLinker HID';charging=$true;full=$false}
 $r4=Get-LumiReportRow $profiles[2] '插线' @{devices=@($d4);sources=@()} @('413D:2131') $true
 if($r4.电量 -ne '档位 4/4' -or $r4.充电状态 -ne '报告充电中' -or ($r4|ConvertTo-Json) -match '100%|已充满'){throw '四格充电测试失败'}
 $d.asleep=$true
 if((Get-LumiReportRow $profiles[2] '' $sample @() $true).电量 -ne '休眠'){throw '休眠测试失败'}
 $d.asleep=$false;$d.levelText='';$d.percent=0;$d.charging=$true
 if((Get-LumiReportRow $profiles[2] '' $sample @() $true).电量 -ne '0%'){throw '零电量测试失败'}
 if((Get-LumiReportRow $profiles[2] '' $sample @() $false).电量 -ne '未收到新快照'){throw '过期测试失败'}
 if((Get-LumiReportRow $profiles[0] '' $sample @('3151:502F') $true).充电状态 -ne '未知'){throw '误判充电'}
 if($FixturePath){
  $samples=@(Get-Content -LiteralPath $FixturePath -Encoding UTF8|Where-Object {$_}|ForEach-Object {$_|ConvertFrom-Json})
  if($samples.Count -ne 5){throw '样本数量异常'}
  $rows=foreach($s in $samples){
   $p=$profiles[([int]$s.profile-1)]
   if(!(Test-LumiResponse $s $s.ticket $s.profile) -or (Test-LumiResponse $s 0 $s.profile) -or (Test-LumiResponse $s $s.ticket 0)){throw '采样匹配失败'}
   Get-LumiReportRow $p '模拟' $s $p.Ids $true
  }
  if($rows[0].各接口上报 -notlike '*5038 49%*502F 42% 充电中*' -or $rows[0].读取来源 -ne 'USB 3151:502F' -or $rows[0].电量 -ne '42%'){throw '双接口测试失败'}
  if($rows[1].各接口上报 -notlike '*未上报电量 充电中*' -or $rows[1].电量 -ne '49%' -or $rows[1].读取来源 -ne '2.4G 3151:5038'){throw '回退测试失败'}
  if($rows[2].电量 -ne '档位 Medium' -or $rows[2].本次没有对应读数的候选接口 -ne '045E:028E'){throw '手柄测试失败'}
  if($rows[3].充电状态 -ne '已充满' -or $rows[3].电量 -ne '100%'){throw '鼠标测试失败'}
  if($rows[4].各接口上报 -notlike '*第2次 HID 379A:6600 休眠*' -or $rows[4].电量 -ne '29%'){throw '耳机测试失败'}
  if(($rows|ConvertTo-Json) -match 'private|60%'){throw '报告过滤测试失败'}
 }
 $base=[pscustomobject]@{Ids=@('0D8C:0334')}
 $cable=[pscustomobject]@{Ids=@('0D8C:0334','379A:6600')}
 $other=[pscustomobject]@{Ids=@('379A:6600')}
 if((Get-IkfCable @($base,$cable,$base)) -ne '379A:6600' -or (Get-IkfCable @($other,$cable,$other)) -ne '0D8C:0334'){throw '插拔方向错误'}
 if((Get-IkfCable @($base,$cable,$other)) -or (Get-IkfCable @($base,$base,$base)) -or (Get-IkfCable @($cable,$cable,$cable))){throw '证据不足时误判'}
 $both=Get-LumiPattern $profiles[1] @($base,$cable,$base)
 if($both -notlike '*0D8C:0334*三步数量不变*379A:6600*随插线新增*'){throw '耳机插拔对照失败'}
 if((Get-LumiPattern $profiles[1] @($base,$cable,$cable)) -notlike '*未还原*'){throw '未还原误判'}
 $common=@('413D:2131,1,FF10,0001,64,64,0,0,0,1','413D:2131,-1,0001,0005,15,0,0,0,0,1')
 $radio=[pscustomobject]@{Ids=@('413D:2131');Port='hub';Hid=$common+@('413D:2131,2,0001,0006,9,0,0,0,0,1')}
 $usb=[pscustomobject]@{Ids=@('413D:2131');Port='direct';UpdatePort='hub';Hid=$common}
 if((Get-LumiPattern $profiles[2] @($radio,$usb,$radio)) -notlike '*USB 直连*'){throw '手柄同编号切换遗漏'}
 $usb.UpdatePort='other'
 if(Test-ChikeTransition @($radio,$usb,$radio)){throw '无关接收器误判'}
 $usb.UpdatePort='hub';$usb.Hid=$radio.Hid
 if(Test-ChikeTransition @($radio,$usb,$radio)){throw '接口未切换误判'}
 $pad=[pscustomobject]@{Ids=@('045E:028E','413D:2131')}
 if((Get-LumiPattern $profiles[2] @($pad,$pad,$pad)) -notlike '*通用 Xbox*'){throw '手柄误认'}
 $more=[pscustomobject]@{Ids=@('0D8C:0334','0D8C:0334')}
 if((Get-LumiPattern $profiles[1] @($base,$more,$base)) -notlike '*随插线新增*'){throw '同编号数量变化遗漏'}
 $field=Format-LumiHid $profiles[1] @('0D8C:0334,3,FF00,0001,64,0,64,1,1,1','413D:2131,2,0001,0001,64,0,64,1,1,1','private')
 if($field -notlike '*电量+充电*' -or $field -match '413D|private'){throw 'HID 字段过滤失败'}
 'USB three-stage counts, same ID, ambiguous Xbox and HID fields passed'
 $duo=@{devices=@(@{key='personal:ikf:0D8C:0334';connected=$true;live=$true;percent=45},@{key='personal:ikf:379A:6600';connected=$true;live=$true;percent=90})}
 if((Get-LumiReportRow $profiles[1] '' $duo @() $true).读取来源 -ne '未合并'){throw '同型号耳机被错误合并'}
 'Device report checks passed'
 exit 0
}
if($ResetIkf){
 Remove-ItemProperty -LiteralPath 'HKCU:\Software\LumiBar' -Name IkfCablePid -ErrorAction SilentlyContinue
 Write-Host '已取消 iKF 接口配对，下次刷新后生效。'
 exit 0
}
$window=[LumiRefresh]::FindWindow('LumiBarWnd',$null)
if($window -eq [IntPtr]::Zero){throw '请先启动 LumiBar。无需退出电量监控。'}
Write-Host '接收器保持插入。仅记录选定设备，不上传数据。'
for($i=0;$i -lt $profiles.Count;$i++){Write-Host ($i+1) $profiles[$i].Name}
$choice=Read-Host '选择一个设备（1 到 4）'
if($choice -notmatch '^[1-4]$'){throw '未选择有效设备'}
$target=$profiles[([int]$choice-1)]
$dir=Join-Path $PSScriptRoot 'logs'
New-Item -ItemType Directory -Path $dir -Force|Out-Null
$out=Join-Path $dir ("设备对照-"+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')+'.csv')
$status=Join-Path $env:LOCALAPPDATA 'LumiBar\device-check.json'
$history=@()
$helper=Join-Path $PSScriptRoot 'InterfaceCheck.exe'
foreach($phase in '唤醒并保持无线连接','插入数据线并等待 10 秒','拔线并恢复无线连接'){
 $null=Read-Host "$phase，准备好后按回车"
 $nodes=@(Get-PnpDevice -PresentOnly|ForEach-Object {
  if($_.InstanceId -match '^USB\\VID_([0-9A-F]{4})&PID_([0-9A-F]{4})\\'){[pscustomobject]@{Id=$Matches[1]+':'+$Matches[2];Instance=$_.InstanceId}}
 })
 $ids=@($nodes.Id)
 $step=[pscustomobject]@{Ids=@($ids|Where-Object {$_ -in $target.Ids});Port=$null;UpdatePort=$null;Hid=@()}
 if($choice -eq 3){
  $step.Port=Get-ChikePort $nodes "413D:2131"
  $step.UpdatePort=Get-ChikePort $nodes "1A34:F517"
 }
 $history+=$step
 $description='未找到接口工具'
 if(Test-Path -LiteralPath $helper){
  $raw=@(& $helper $choice)
  if($LASTEXITCODE -eq 0){$step.Hid=$raw;$description=Format-LumiHid $target $raw}else{$description='读取接口失败'}
 }
 $ticket=Get-Random -Minimum 1 -Maximum 2147483647
 $ack=[IntPtr]::Zero
 $sent=[LumiRefresh]::SendMessageTimeoutW($window,0x8054,[IntPtr]([int]$choice),[IntPtr]$ticket,2,3000,[ref]$ack)
 if($sent -eq [IntPtr]::Zero -or $ack.ToInt64() -ne 1){throw '请求未被接收。请确认正在运行 LumiBar 0.4.4 或更高版本，并等待上一次采样结束。'}
 $fresh=$false;$snapshot=$null
 $watch=[Diagnostics.Stopwatch]::StartNew()
 while($watch.Elapsed.TotalSeconds -lt 35){
  Start-Sleep -Milliseconds 300
  if(Test-Path -LiteralPath $status){
   try{$s=Get-Content -LiteralPath $status -Encoding UTF8 -Raw|ConvertFrom-Json}catch{continue}
   if(Test-LumiResponse $s $ticket $choice){$snapshot=$s;$fresh=$true;break}
  }
 }
 $row=Get-LumiReportRow $target $phase $snapshot $ids $fresh
 $row|Add-Member -NotePropertyName 'HID描述' -NotePropertyValue $description
 $pattern=Get-LumiPattern $target $history
 $row|Add-Member -NotePropertyName '三步USB设备数对照' -NotePropertyValue $pattern
 $row|Export-Csv -LiteralPath $out -Encoding UTF8 -NoTypeInformation -Append
 Write-Host $row.电量 $row.充电状态 $row.读取来源
 if($row.各接口上报){Write-Host $row.各接口上报}
 if($row.本次没有对应读数的候选接口){Write-Host '没有对应读数的候选接口' $row.本次没有对应读数的候选接口}
}
Write-Host $pattern
if($choice -eq '2'){
 $cableId=Get-IkfCable $history
 if($cableId){
  Write-Host "本次只有插线时出现 $cableId。请确认全程仅操作同一副 iKF，接收器未拔下。"
  if((Read-Host '输入 Y 保存这组接口，0.4.8 起下次轮询时合并。回车只保存报告') -eq 'Y'){
   $settings='HKCU:\Software\LumiBar'
   if(!(Test-Path $settings)){New-Item -Path $settings|Out-Null}
   New-ItemProperty -Path $settings -Name IkfCablePid -PropertyType DWord -Value ([Convert]::ToInt32($cableId.Split(':')[1],16)) -Force|Out-Null
   Write-Host '已保存。需要取消时使用 DeviceCheck.ps1 -ResetIkf。'
  }
 }else{Write-Host '接口变化不足以确认配对，未更改已保存的设置。'}
}
Write-Host "记录完成，报告位于 $out"
Write-Host '候选接口只表示设备枚举情况。通用 Xbox 接口不能单独确认设备身份，插线也不能直接证明正在充电。'
