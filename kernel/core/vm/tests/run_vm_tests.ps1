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
  [string]$NegativeElf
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

function Assert-VmSymbols {
  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    'address_space_create',
    'address_space_destroy',
    'copy_from_user',
    'copy_to_user',
    'copy_string_from_user',
    'vm_system_init',
    'vm_cpu_init'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required VM symbol: $symbol"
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

Assert-VmSymbols

$positiveExit = Invoke-QemuCase 'vm-smoke' $SmokeElf $true
$negativeExit = Invoke-QemuCase 'vm-negative' $NegativeElf $false

Write-Host "VM symbols and linkage: PASS"
Write-Host "QEMU 4-hart Sv39 and usercopy: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
