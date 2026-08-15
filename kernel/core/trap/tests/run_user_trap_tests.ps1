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
  [string]$UnpreparedElf,

  [Parameter(Mandatory = $true)]
  [string]$InvalidReturnElf,

  [Parameter(Mandatory = $true)]
  [string]$IllegalInstructionElf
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

function Assert-UserTrapSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    '__trampoline_start',
    '__trampoline_end',
    'user_trap_vector',
    'user_trap_return_asm',
    'trap_handle_user',
    'trap_return_to_user'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required user Trap symbol: $symbol"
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

Assert-UserTrapSymbols

$positiveExit = Invoke-QemuCase 'user-trap-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'user-trap-negative' $NegativeElf $false
Assert-QemuFailStop 'user-trap-no-current' $NoCurrentElf
Assert-QemuFailStop 'user-trap-unprepared' $UnpreparedElf
Assert-QemuFailStop 'user-trap-invalid-return' $InvalidReturnElf
Assert-QemuFailStop 'user-trap-illegal-instruction' $IllegalInstructionElf

Write-Host "User Trap symbols and production linkage: PASS"
Write-Host "QEMU 4-hart U-mode Trap, syscall, migration, and register preservation: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
Write-Host "QEMU missing-current-process fail-stop: PASS"
Write-Host "QEMU unprepared-process fail-stop: PASS"
Write-Host "QEMU invalid-user-return fail-stop: PASS"
Write-Host "QEMU user illegal-instruction fail-stop: PASS"
