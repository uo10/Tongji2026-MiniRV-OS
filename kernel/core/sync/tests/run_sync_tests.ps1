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
  [string]$DoubleAcquireElf,

  [Parameter(Mandatory = $true)]
  [string]$WrongReleaseElf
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

function Assert-SyncSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    'sync_cpu_init',
    'spinlock_init',
    'spinlock_acquire',
    'spinlock_release',
    'spinlock_holding'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required sync symbol: $symbol"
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

function Invoke-QemuCase {
  param(
    [string]$Name,
    [string]$Elf,
    [bool]$ExpectSuccess
  )

  $arguments = @(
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

  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList $arguments `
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

  $arguments = @(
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

  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList $arguments `
      -WindowStyle Hidden `
      -PassThru

  if ($process.WaitForExit(3000)) {
    throw "Fail-stop QEMU case '$Name' unexpectedly exited with code $($process.ExitCode)."
  }

  Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
}

Assert-SyncSymbols

$positiveExit = Invoke-QemuCase 'sync-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'sync-negative' $NegativeElf $false
Assert-QemuFailStop 'sync-double-acquire' $DoubleAcquireElf
Assert-QemuFailStop 'sync-wrong-release' $WrongReleaseElf

Write-Host "Sync symbols and linkage: PASS"
Write-Host "QEMU 4-hart spinlock and interrupt nesting: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
Write-Host "QEMU recursive-acquire fail-stop: PASS"
Write-Host "QEMU wrong-owner release fail-stop: PASS"
