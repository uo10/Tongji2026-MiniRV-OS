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
  [string]$OomElf,

  [Parameter(Mandatory = $true)]
  [string]$NoCurrentElf,

  [Parameter(Mandatory = $true)]
  [string]$LockedElf
)

$ErrorActionPreference = 'Stop'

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

function Assert-ExecSymbols {
  $productionNames = Get-DefinedNames $ProductionElf
  $requiredProduction = @(
    'process_fork',
    'process_exec_syscall',
    'process_syscalls_register',
    'vfs_open_kernel',
    'vfs_read_at',
    'vfs_close_kernel',
    'process_io_clone',
    'process_io_destroy'
  )

  foreach ($symbol in $requiredProduction) {
    if ($productionNames -notcontains $symbol) {
      throw "Missing production exec dependency: $symbol"
    }
  }
  if ($productionNames -contains 'process_create_first_user') {
    throw 'Deferred first-user interface unexpectedly has an implementation.'
  }
  if ($productionNames -contains 'exec_test_vfs_reset' -or
      $productionNames -contains 'fork_test_io_reset') {
    throw 'Production ELF unexpectedly links an A test double.'
  }

  foreach ($elf in @(
      $SmokeElf,
      $NegativeElf,
      $OomElf,
      $NoCurrentElf,
      $LockedElf)) {
    $names = Get-DefinedNames $elf
    foreach ($symbol in @(
        'process_exec_syscall',
        'process_syscalls_register',
        'trap_exec_process')) {
      if ($names -notcontains $symbol) {
        throw "Exec test image is missing A symbol '$symbol': $elf"
      }
    }
    Assert-NoUndefinedSymbols $elf
  }

  Assert-NoUndefinedSymbols $ProductionElf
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

Assert-ExecSymbols

$positiveExit = Invoke-QemuCase 'exec-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'exec-negative' $NegativeElf $false
$oomExit = Invoke-QemuCase 'exec-oom-rollback' $OomElf $true
Assert-QemuFailStop 'exec-without-current-process' $NoCurrentElf
Assert-QemuFailStop 'exec-while-holding-spinlock' $LockedElf

Write-Host 'Exec production symbols and real B VFS/process_io linkage: PASS'
Write-Host "QEMU ELF load, argv stack, image replacement, and cleanup: PASS (exit $positiveExit)"
Write-Host "QEMU injected-test-failure reverse check: PASS (observed exit $negativeExit)"
Write-Host "QEMU memory-exhaustion transaction rollback: PASS (exit $oomExit)"
Write-Host 'QEMU no-current-process fail-stop: PASS'
Write-Host 'QEMU held-spinlock fail-stop: PASS'
