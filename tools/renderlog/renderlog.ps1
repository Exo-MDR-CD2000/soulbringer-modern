<#
  Install or remove the renderer logging proxy (build/renderlog/*.dll) in a Soulbringer folder.

    renderlog.ps1 install dx6 <game folder>            log the DX6 renderer
    renderlog.ps1 install dx7 <game folder>            log the DX7 renderer, Soulbringer Modern OFF (the original renderer)
    renderlog.ps1 install dx7 <game folder> -WithMod   log the DX7 renderer with Soulbringer Modern in between
    renderlog.ps1 remove  <game folder>                put everything back

  The game must be closed. The renderer DLLs sit in the game folder and in data\Stealth\Render;
  both places are handled. Nothing is deleted that the script did not put there: a DLL that is
  moved aside keeps its name with "_orig" (DX6) or "_sbm" (Soulbringer Modern's proxy) and is
  moved back by "remove". Logs: <game folder>\RenderLog_<renderer>_<exe>_<pid>.log
#>
param(
  [Parameter(Mandatory, Position=0)][ValidateSet('install','remove')][string]$Action,
  [Parameter(Position=1)][string]$A,
  [Parameter(Position=2)][string]$B,
  [switch]$WithMod
)
$ErrorActionPreference = 'Stop'
if ($Action -eq 'install') { $Renderer = $A; $Game = $B } else { $Game = $A }
if (-not $Game -or -not (Test-Path (Join-Path $Game 'SoulbringeVCnoeax.exe'))) { throw "not a Soulbringer folder: '$Game'" }
if ($Action -eq 'install' -and $Renderer -notin 'dx6','dx7') { throw "renderer must be dx6 or dx7" }
if (Get-Process SoulbringeVCnoeax, SoulbringeVC, Soulbringer -ErrorAction SilentlyContinue) { throw "close the game and the launcher first" }

$build = Join-Path $PSScriptRoot '..\..\build\renderlog'
$dirs  = @($Game, (Join-Path $Game 'data\Stealth\Render'))
function Is-Logger($f) { (Test-Path $f) -and ([IO.File]::ReadAllText($f, [Text.Encoding]::ASCII) -match 'renderlog \(') }

if ($Action -eq 'install') {
  $lib = if ($Renderer -eq 'dx6') { 'D3d6Lib' } else { 'D3d7Lib' }
  $logger = Join-Path $build "$lib.dll"
  if (-not (Test-Path $logger)) { throw "build it first: tools/renderlog/build.sh" }
  $render = Join-Path $Game 'data\Stealth\Render'
  foreach ($d in $dirs) {
    $dll = Join-Path $d "$lib.dll"
    if ($Renderer -eq 'dx6') {
      $orig = Join-Path $d 'D3d6Lib_orig.dll'
      if (Is-Logger $dll) { Write-Host "$dll : logger already there" }
      elseif (Test-Path $dll) { Move-Item $dll $orig; Write-Host "$dll -> D3d6Lib_orig.dll" }
      else { Copy-Item (Join-Path $render 'D3d6Lib_orig.dll') $orig -ErrorAction SilentlyContinue
             if (-not (Test-Path $orig)) { Copy-Item (Join-Path $render 'D3d6Lib.dll') $orig }
             New-Item -ItemType File (Join-Path $d 'D3d6Lib.renderlog-created') -Force | Out-Null; Write-Host "$d : original copied as D3d6Lib_orig.dll" }
      Copy-Item $logger $dll -Force
    } else {
      $sbm = Join-Path $d 'D3d7Lib_sbm.dll'
      if (-not (Test-Path (Join-Path $d 'D3d7Lib_orig.dll'))) { Write-Host "$d : no D3d7Lib_orig.dll (Soulbringer Modern not installed here), skipped"; continue }
      if (-not (Is-Logger $dll)) { Move-Item $dll $sbm; Write-Host "$dll -> D3d7Lib_sbm.dll (Soulbringer Modern's proxy)" }
      Copy-Item $logger $dll -Force
      $target = if ($WithMod) { 'D3d7Lib_sbm.dll' } else { 'D3d7Lib_orig.dll' }
      Set-Content -Encoding ASCII (Join-Path $d 'RenderLog.ini') "[D3d7Lib]`r`nTarget=$target`r`nInterval=10`r`n"   # one section per renderer: the DX6 logger reads the same file
      Write-Host "$d : logger -> $target"
    }
  }
  Write-Host "installed; choose the matching renderer in the launcher ($Renderer)"
} else {
  foreach ($d in $dirs) {
    $d6 = Join-Path $d 'D3d6Lib.dll'; $d6o = Join-Path $d 'D3d6Lib_orig.dll'; $mark = Join-Path $d 'D3d6Lib.renderlog-created'
    if (Is-Logger $d6) {
      Remove-Item $d6
      if (Test-Path $mark) { Remove-Item $d6o, $mark -ErrorAction SilentlyContinue; Write-Host "$d : DX6 logger removed" }
      elseif (Test-Path $d6o) { Move-Item $d6o $d6; Write-Host "$d : D3d6Lib.dll restored" }
    }
    $d7 = Join-Path $d 'D3d7Lib.dll'; $sbm = Join-Path $d 'D3d7Lib_sbm.dll'
    if ((Is-Logger $d7) -and (Test-Path $sbm)) { Remove-Item $d7; Move-Item $sbm $d7; Write-Host "$d : Soulbringer Modern's D3d7Lib.dll restored" }
    Remove-Item (Join-Path $d 'RenderLog.ini') -ErrorAction SilentlyContinue
  }
  Write-Host "removed"
}
