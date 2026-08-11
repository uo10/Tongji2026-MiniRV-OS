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
  [string]$SleepWithoutLockElf,

  [Parameter(Mandatory = $true)]
  [string]$NullChannelElf,

  [Parameter(Mandatory = $true)]
  [string]$WaitWithLockElf,

  [Parameter(Mandatory = $true)]
  [string]$ExitWithLockElf,

  [Parameter(Mandatory = $true)]
  [string]$IoContextElf,

  [Parameter(Mandatory = $true)]
  [string]$ExitWithChildElf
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

function Assert-LifecycleSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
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
      throw "Missing required process lifecycle symbol: $symbol"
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

Assert-LifecycleSymbols

$positiveExit = Invoke-QemuCase 'process-lifecycle-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'process-lifecycle-negative' $NegativeElf $false
Assert-QemuFailStop 'sleep-without-lock' $SleepWithoutLockElf
Assert-QemuFailStop 'sleep-null-channel' $NullChannelElf
Assert-QemuFailStop 'wait-with-lock' $WaitWithLockElf
Assert-QemuFailStop 'exit-with-lock' $ExitWithLockElf
Assert-QemuFailStop 'exit-with-io-context' $IoContextElf
Assert-QemuFailStop 'exit-with-live-child' $ExitWithChildElf

Write-Host "Process lifecycle symbols and production linkage: PASS"
Write-Host "QEMU parent wait, child exit, sleep/wakeup, and reclaim: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
Write-Host "QEMU sleep-without-lock fail-stop: PASS"
Write-Host "QEMU null-channel sleep fail-stop: PASS"
Write-Host "QEMU wait-with-lock fail-stop: PASS"
Write-Host "QEMU exit-with-lock fail-stop: PASS"
Write-Host "QEMU malformed process-io ownership fail-stop: PASS"
Write-Host "QEMU live-child exit fail-stop: PASS"
