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
  [string]$IoFailureElf,

  [Parameter(Mandatory = $true)]
  [string]$TrapOomElf,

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

function Assert-ForkSymbols {
  $productionNames = Get-DefinedNames $ProductionElf
  $requiredProduction = @(
    'process_fork',
    'process_io_clone',
    'process_io_destroy'
  )

  foreach ($symbol in $requiredProduction) {
    if ($productionNames -notcontains $symbol) {
      throw "Missing production fork dependency: $symbol"
    }
  }
  if ($productionNames -contains 'process_create_first_user') {
    throw 'Deferred first-user interface unexpectedly has an implementation.'
  }

  foreach ($elf in @(
      $SmokeElf,
      $NegativeElf,
      $IoFailureElf,
      $TrapOomElf,
      $NoCurrentElf,
      $LockedElf)) {
    $names = Get-DefinedNames $elf
    if ($names -notcontains 'process_fork' -or
        $names -notcontains 'trap_clone_process') {
      throw "Fork test image is missing A fork symbols: $elf"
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

Assert-ForkSymbols

$positiveExit = Invoke-QemuCase 'fork-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'fork-negative' $NegativeElf $false
$ioFailureExit = Invoke-QemuCase 'fork-io-failure' $IoFailureElf $true
$trapOomExit = Invoke-QemuCase 'fork-trap-oom' $TrapOomElf $true
Assert-QemuFailStop 'fork-without-current-process' $NoCurrentElf
Assert-QemuFailStop 'fork-while-holding-spinlock' $LockedElf

Write-Host 'Fork production symbols and real process_io linkage: PASS'
Write-Host "QEMU fork parent/child return, Trap context, VM isolation, and cleanup: PASS (exit $positiveExit)"
Write-Host "QEMU injected-test-failure reverse check: PASS (observed exit $negativeExit)"
Write-Host "QEMU process_io clone failure rollback: PASS (exit $ioFailureExit)"
Write-Host "QEMU Trap-frame allocation failure rollback: PASS (exit $trapOomExit)"
Write-Host 'QEMU no-current-process fail-stop: PASS'
Write-Host 'QEMU held-spinlock fail-stop: PASS'
