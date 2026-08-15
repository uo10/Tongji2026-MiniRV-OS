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
  [string]$NoCurrentElf,

  [Parameter(Mandatory = $true)]
  [string]$EnabledInterruptsElf,

  [Parameter(Mandatory = $true)]
  [string]$AttachedContextElf,

  [Parameter(Mandatory = $true)]
  [string]$TimerDisabledElf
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

function Assert-PreemptionSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    'interrupt_handle_timer',
    'scheduler_preempt_current',
    'trap_handle_user',
    'user_trap_vector'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required preemption symbol: $symbol"
    }
  }

  $undefined = & $Nm -u $ProductionElf 2>&1
  if ($LASTEXITCODE -ne 0) {
    throw "$Nm failed while checking undefined symbols."
  }

  if (($undefined -join '').Trim().Length -ne 0) {
    throw "Production image has undefined symbols: $($undefined -join ', ')"
  }

  $testSymbols = Invoke-CheckedTool $Nm @('--defined-only', $SmokeElf)
  $testDefinedNames = @(
    $testSymbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  if ($testDefinedNames -notcontains 'scheduler_preemption_count') {
    throw 'Missing preemption counter in the smoke-test image.'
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

function Stop-TestProcess {
  param([System.Diagnostics.Process]$Process)

  Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
  $Process.WaitForExit()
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
    Stop-TestProcess $process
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

function Assert-QemuStillRunning {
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
    throw "QEMU case '$Name' unexpectedly exited with code $($process.ExitCode)."
  }

  Stop-TestProcess $process
}

Assert-PreemptionSymbols

$positiveExit = Invoke-QemuCase 'preemption-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'preemption-negative' $NegativeElf $false
Assert-QemuStillRunning 'preemption-no-current' $NoCurrentElf
Assert-QemuStillRunning `
    'preemption-enabled-interrupts' $EnabledInterruptsElf
Assert-QemuStillRunning `
    'preemption-attached-context' $AttachedContextElf
Assert-QemuStillRunning `
    'preemption-timer-disabled-starvation' $TimerDisabledElf

Write-Host "Preemption symbols and production linkage: PASS"
Write-Host "QEMU 4-hart U-mode timer preemption and migration: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
Write-Host "QEMU missing-current-process fail-stop: PASS"
Write-Host "QEMU enabled-interrupt preemption fail-stop: PASS"
Write-Host "QEMU attached-syscall-context preemption fail-stop: PASS"
Write-Host "QEMU timer-disabled controller starvation witness: PASS"
