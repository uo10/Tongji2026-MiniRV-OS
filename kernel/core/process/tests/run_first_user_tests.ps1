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
  [string]$RollbackElf,

  [Parameter(Mandatory = $true)]
  [string]$DuplicateElf,

  [Parameter(Mandatory = $true)]
  [string]$LockedElf,

  [Parameter(Mandatory = $true)]
  [string]$CurrentElf,

  [Parameter(Mandatory = $true)]
  [string]$WrongHartElf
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

function Assert-FirstUserSymbols {
  $productionNames = Get-DefinedNames $ProductionElf
  foreach ($symbol in @(
      'process_create_first_user',
      'process_user_image_load_kernel',
      'filesystem_init_late',
      'process_io_create',
      'process_io_destroy',
      'vfs_open_kernel',
      'vfs_read_at',
      'vfs_close_kernel')) {
    if ($productionNames -notcontains $symbol) {
      throw "Missing production first-user dependency: $symbol"
    }
  }
  foreach ($symbol in @(
      'exec_test_vfs_reset',
      'fork_test_io_reset',
      'first_user_test_storage_reset')) {
    if ($productionNames -contains $symbol) {
      throw "Production ELF unexpectedly links test double: $symbol"
    }
  }
  Assert-NoUndefinedSymbols $ProductionElf

  foreach ($elf in @(
      $SmokeElf,
      $NegativeElf,
      $RollbackElf,
      $DuplicateElf,
      $LockedElf,
      $CurrentElf,
      $WrongHartElf)) {
    $names = Get-DefinedNames $elf
    foreach ($symbol in @(
        'process_create_first_user',
        'process_prepare_first_user_current',
        'trap_prepare_current_process')) {
      if ($names -notcontains $symbol) {
        throw "First-user test image is missing A symbol '$symbol': $elf"
      }
    }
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

Assert-FirstUserSymbols

$positiveExit = Invoke-QemuCase 'first-user-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'first-user-negative' $NegativeElf $false
$rollbackExit = Invoke-QemuCase 'first-user-rollback' $RollbackElf $true
Assert-QemuFailStop 'first-user-duplicate' $DuplicateElf
Assert-QemuFailStop 'first-user-held-lock' $LockedElf
Assert-QemuFailStop 'first-user-current-context' $CurrentElf
Assert-QemuFailStop 'first-user-wrong-hart' $WrongHartElf

Write-Host 'First-user production symbols and real B linkage: PASS'
Write-Host "QEMU PID 1 /init load and U-mode entry: PASS (exit $positiveExit)"
Write-Host "QEMU injected-test-failure reverse check: PASS (observed exit $negativeExit)"
Write-Host "QEMU initialization failure and OOM rollback: PASS (exit $rollbackExit)"
Write-Host 'QEMU duplicate request fail-stop: PASS'
Write-Host 'QEMU held-spinlock fail-stop: PASS'
Write-Host 'QEMU current-process-context fail-stop: PASS'
Write-Host 'QEMU non-boot-hart fail-stop: PASS'
