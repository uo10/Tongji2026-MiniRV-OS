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
  [string]$UninitializedElf,

  [Parameter(Mandatory = $true)]
  [string]$DoubleAttachElf,

  [Parameter(Mandatory = $true)]
  [string]$ReapRunningElf,

  [Parameter(Mandatory = $true)]
  [string]$InvalidSleepElf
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

function Assert-ProcessSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    'process_system_init',
    'process_current',
    'process_current_address_space',
    'process_current_io',
    'process_current_id',
    'process_sleep',
    'process_wakeup',
    'process_fork',
    'process_exit',
    'process_wait'
  )
  $deferredSymbols = @(
    'process_create_first_user'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required process foundation symbol: $symbol"
    }
  }

  foreach ($symbol in $deferredSymbols) {
    if ($definedNames -contains $symbol) {
      throw "Deferred process symbol unexpectedly has an implementation: $symbol"
    }
  }

  $undefined = & $Nm -u $ProductionElf 2>&1
  if ($LASTEXITCODE -ne 0) {
    throw "$Nm failed while checking undefined symbols."
  }

  if (($undefined -join '').Trim().Length -ne 0) {
    throw "Production image has undefined symbols: $($undefined -join ', ')"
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

Assert-ProcessSymbols

$positiveExit = Invoke-QemuCase 'process-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'process-negative' $NegativeElf $false
Assert-QemuFailStop 'process-uninitialized' $UninitializedElf
Assert-QemuFailStop 'process-double-attach' $DoubleAttachElf
Assert-QemuFailStop 'process-reap-running' $ReapRunningElf
Assert-QemuFailStop 'process-invalid-sleep' $InvalidSleepElf

Write-Host "Process foundation symbols and linkage: PASS"
Write-Host "QEMU 4-hart PCB, lifecycle, migration, and exhaustion: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
Write-Host "QEMU uninitialized-use fail-stop: PASS"
Write-Host "QEMU double-attach fail-stop: PASS"
Write-Host "QEMU running-process reap fail-stop: PASS"
Write-Host "QEMU invalid-sleep transition fail-stop: PASS"
