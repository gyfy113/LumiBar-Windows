param([switch]$SelfTest)
$ErrorActionPreference='Stop'
$stages=@('双耳在仓外，合盖','双耳在仓外，开盖','仅左耳入仓，保持开盖','仅右耳入仓，保持开盖','双耳入仓，保持开盖','双耳入仓，合盖','双耳入仓，开盖，给仓插线充电')
$labels=@{offline='未检测到在线的目标耳机';ambiguous='多副目标耳机在线';unavailable='通道不可用';timeout='未收到可识别响应';rejected='设备拒绝查询';unknown='设备未上报有效电量';reading='收到电量';no_data='本次未读取到数据'}
function Format-Part([int]$v,[int]$chg){
 if($v -lt 0 -or $v -gt 100){return '未知'}
 if($chg){return "$v%（充电）"}
 return "$v%"
}
function New-SampleRow($stage,$line){
 $v=$line.Split(',')
 if($v.Count -ne 8 -or $v[0] -notin @('Windows','FastPair','FD2D') -or !$labels.ContainsKey($v[1])){throw '采样返回格式异常'}
 [pscustomobject]@{
  本地时间=Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
  阶段=$stage
  来源=$v[0]
  状态=$labels[$v[1]]
  左耳=Format-Part $v[2] $v[5]
  右耳=Format-Part $v[3] $v[6]
  充电仓=Format-Part $v[4] $v[7]
 }
}
if($SelfTest){
 $rows=@(New-SampleRow '模拟' 'FD2D,reading,97,99,39,1,1,0'
 New-SampleRow '模拟' 'FD2D,reading,97,99,-1,0,0,0'
 New-SampleRow '模拟' 'FastPair,reading,-1,-1,0,0,0,1'
 New-SampleRow '模拟' 'Windows,offline,-1,-1,-1,0,0,0')
 $r=@($rows|ConvertTo-Csv -NoTypeInformation|ConvertFrom-Csv)
 if($stages.Count -ne 7 -or $r[0].充电仓 -ne '39%' -or $r[0].左耳 -ne '97%（充电）' -or $r[1].充电仓 -ne '未知' -or $r[2].充电仓 -ne '0%（充电）' -or $r[3].状态 -ne $labels.offline){throw '离线测试失败'}
 'Redmi seven-stage CSV checks passed'
 exit 0
}
$exe=Join-Path $PSScriptRoot 'RedmiCheck.exe'
if(!(Test-Path -LiteralPath $exe)){throw '未找到配套的 RedmiCheck.exe'}
$dir=Join-Path $PSScriptRoot 'logs'
New-Item -ItemType Directory -Path $dir -Force|Out-Null
$out=Join-Path $dir ('Redmi-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')+'.csv')
Write-Host '请使用已配对的 Redmi Buds 6 青春版，保持电脑蓝牙开启。仅在按回车后查询。'
Write-Host '数据仅保存在本地。合盖后蓝牙可能断开，重新开盖后请先等待耳机连回电脑。'
$i=0
while($i -lt $stages.Count){
 $stage=$stages[$i]
 $cmd=Read-Host "[$($i+1)/7] $stage。回车采样，S 跳过，Q 结束"
 if($cmd -eq 'q'){break}
 if($cmd -eq 's'){$i++;continue}
 if($cmd){continue}
 $lines=@(& $exe --sample)
 if($LASTEXITCODE -ne 0 -or !$lines.Count){throw '采样程序异常退出'}
 foreach($line in $lines){
  $r=New-SampleRow $stage $line
  $r|Export-Csv -LiteralPath $out -Encoding UTF8 -Append -NoTypeInformation
  Write-Host "$($r.来源) $($r.状态)  左耳 $($r.左耳)  右耳 $($r.右耳)  仓 $($r.充电仓)"
 }
 $next=Read-Host '回车继续下一步，R 重测当前步骤，Q 结束'
 if($next -eq 'q'){break}
 if($next -ne 'r'){$i++}
}
if(Test-Path -LiteralPath $out){Write-Host "已保存 $out"}
