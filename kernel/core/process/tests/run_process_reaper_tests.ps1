param(
  [Parameter(Mandatory = $true)]
  [string]$Nm,

  [Parameter(Mandatory = $true)]
  [string]$Qemu,

  [Parameter(Mandatory = $true)]
  [string]$ProductionElf,

  [Parameter(Mandatory = $true)]
  [string]$SmokeElf,

  [Parameter(Mandatory = $true)]
  [string]$NegativeElf,

  [Parameter(Mandatory = $true)]
  [string]$ExitElf,

  [Parameter(Mandatory = $true)]
  [string]$DuplicateElf,

  [Parameter(Mandatory = $true)]
  [string]$InvalidElf,

  [Parameter(Mandatory = $true)]
  [string]$LockedElf
)

$ErrorActionPreference = 'Stop'

if ($env:MINIRV_WSL_START_PROCESS_BRIDGE) {
  . $env:MINIRV_WSL_START_PROCESS_BRIDGE
}

function Invoke-CheckedTool {
  param(
    [string]$Tool,
    [string[]]$Arguments
  )

  $output = & $Tool @Arguments 2>&1
  if ($LASTEXITCODE -ne 0) {
    throw "$Tool failed: $($output -join [Environment]::NewLine)"
  }
  return $output
}

function Get-DefinedNames {
  param([string]$Elf)

  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $Elf)
  return @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
}

function Assert-NoUndefinedSymbols {
  param([string]$Elf)

  $undefined = & $Nm -u $Elf 2>&1
  if ($LASTEXITCODE -ne 0) {
    throw "$Nm failed while checking undefined symbols in $Elf."
  }
  if (($undefined -join '').Trim().Length -ne 0) {
    throw "ELF has undefined symbols: $($undefined -join ', ')"
  }
}

function Assert-ReaperSymbols {
  $productionNames = Get-DefinedNames $ProductionElf
  foreach ($symbol in @(
      'process_register_system_reaper',
      'process_create_first_user',
      'process_exit',
      'process_wait')) {
    if ($productionNames -notcontains $symbol) {
      throw "Missing process reaper dependency: $symbol"
    }
  }
  Assert-NoUndefinedSymbols $ProductionElf

  foreach ($elf in @(
      $SmokeElf,
      $NegativeElf,
      $ExitElf,
      $DuplicateElf,
      $InvalidElf,
      $LockedElf)) {
    Assert-NoUndefinedSymbols $elf
  }
}

function Get-QemuArguments {
  param([string]$Elf)

  return @(
    '-machine', 'virt',
    '-bios', 'none',
    '-kernel', $Elf,
    '-m', '128M',
    '-smp', '4',
    '-display', 'none',
    '-serial', 'none',
    '-monitor', 'none',
    '-no-reboot'
  )
}

function Invoke-QemuCase {
  param(
    [string]$Name,
    [string]$Elf,
    [bool]$ExpectSuccess
  )

  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList (Get-QemuArguments $Elf) `
      -WindowStyle Hidden `
      -PassThru

  if (-not $process.WaitForExit(30000)) {
    Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
    throw "QEMU case '$Name' timed out."
  }
  $process.WaitForExit()
  $exitCode = $process.ExitCode
  if ($ExpectSuccess -and $exitCode -ne 0) {
    throw "QEMU case '$Name' failed with exit code $exitCode."
  }
  if (-not $ExpectSuccess -and $exitCode -eq 0) {
    throw "Negative QEMU case '$Name' unexpectedly passed."
  }
  return $exitCode
}

function Assert-QemuFailStop {
  param(
    [string]$Name,
    [string]$Elf
  )

  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList (Get-QemuArguments $Elf) `
      -WindowStyle Hidden `
      -PassThru

  if ($process.WaitForExit(3000)) {
    throw "Fail-stop QEMU case '$Name' unexpectedly exited with code $($process.ExitCode)."
  }
  Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
}

Assert-ReaperSymbols

$positiveExit = Invoke-QemuCase 'process-reaper-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'process-reaper-negative' $NegativeElf $false
Assert-QemuFailStop 'system-reaper-exit' $ExitElf
Assert-QemuFailStop 'duplicate-reaper-registration' $DuplicateElf
Assert-QemuFailStop 'invalid-reaper-registration' $InvalidElf
Assert-QemuFailStop 'locked-reaper-registration' $LockedElf

Write-Host 'Process reaper symbols and production linkage: PASS'
Write-Host "QEMU orphan adoption and PID 1 reap: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure reverse check: PASS (observed exit $negativeExit)"
Write-Host 'QEMU system reaper exit fail-stop: PASS'
Write-Host 'QEMU duplicate reaper registration fail-stop: PASS'
Write-Host 'QEMU invalid reaper registration fail-stop: PASS'
Write-Host 'QEMU held-spinlock reaper registration fail-stop: PASS'
