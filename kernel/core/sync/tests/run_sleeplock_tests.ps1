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
  [string]$NoProcessElf,

  [Parameter(Mandatory = $true)]
  [string]$RecursiveElf,

  [Parameter(Mandatory = $true)]
  [string]$UnlockedReleaseElf,

  [Parameter(Mandatory = $true)]
  [string]$WrongOwnerElf,

  [Parameter(Mandatory = $true)]
  [string]$WithSpinlockElf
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

function Assert-SleeplockSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    'sleeplock_init',
    'sleeplock_acquire',
    'sleeplock_release'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required sleeplock symbol: $symbol"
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

Assert-SleeplockSymbols

$positiveExit = Invoke-QemuCase 'sleeplock-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'sleeplock-negative' $NegativeElf $false
Assert-QemuFailStop 'sleeplock-uninitialized' $UninitializedElf
Assert-QemuFailStop 'sleeplock-no-process' $NoProcessElf
Assert-QemuFailStop 'sleeplock-recursive' $RecursiveElf
Assert-QemuFailStop 'sleeplock-unlocked-release' $UnlockedReleaseElf
Assert-QemuFailStop 'sleeplock-wrong-owner' $WrongOwnerElf
Assert-QemuFailStop 'sleeplock-with-spinlock' $WithSpinlockElf

Write-Host "Sleeplock symbols and production linkage: PASS"
Write-Host "QEMU 4-hart blocking, wakeup, and ownership: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
Write-Host "QEMU uninitialized sleeplock fail-stop: PASS"
Write-Host "QEMU no-process acquire fail-stop: PASS"
Write-Host "QEMU recursive acquire fail-stop: PASS"
Write-Host "QEMU unlocked release fail-stop: PASS"
Write-Host "QEMU wrong-process release fail-stop: PASS"
Write-Host "QEMU spinlock-held acquire fail-stop: PASS"
