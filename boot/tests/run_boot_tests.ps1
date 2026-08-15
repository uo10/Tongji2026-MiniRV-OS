param(
  [Parameter(Mandatory = $true)]
  [string]$ReadElf,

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

function Assert-ElfContract {
  $header = Invoke-CheckedTool $ReadElf @('-h', $ProductionElf)
  $headerText = $header -join [Environment]::NewLine

  if ($headerText -notmatch 'Class:\s+ELF64') {
    throw 'Production image is not ELF64.'
  }

  if ($headerText -notmatch 'Machine:\s+RISC-V') {
    throw 'Production image is not a RISC-V ELF.'
  }

  if ($headerText -notmatch 'Entry point address:\s+0x80000000') {
    throw 'Production entry point is not 0x80000000.'
  }

  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $ProductionElf)
  $definedNames = @(
    $symbols | ForEach-Object {
      $fields = $_ -split '\s+'
      $fields[$fields.Length - 1]
    }
  )
  $requiredSymbols = @(
    '_start',
    'kernel_main',
    '__bss_start',
    '__bss_end',
    '__boot_stack_bottom',
    '__boot_stack_top',
    'boot_bss_ready'
  )

  foreach ($symbol in $requiredSymbols) {
    if ($definedNames -notcontains $symbol) {
      throw "Missing required boot symbol: $symbol"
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

function Get-SymbolAddress {
  param(
    [string]$Elf,
    [string]$Symbol
  )

  $symbols = Invoke-CheckedTool $Nm @('--defined-only', $Elf)
  foreach ($line in $symbols) {
    if ($line -match "^([0-9a-fA-F]+)\s+\w\s+$([regex]::Escape($Symbol))$") {
      return "0x$($Matches[1])"
    }
  }

  throw "Unable to locate symbol $Symbol in $Elf."
}

function Invoke-QemuCase {
  param(
    [string]$Name,
    [string]$Elf,
    [string]$BssAddress,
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
    '-no-reboot',
    '-device',
    "loader,addr=$BssAddress,data=0xa5a5a5a5a5a5a5a5,data-len=8"
  )

  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList $arguments `
      -WindowStyle Hidden `
      -PassThru

  if (-not $process.WaitForExit(10000)) {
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

Assert-ElfContract

$smokeBssAddress = Get-SymbolAddress $SmokeElf 'boot_test_bss_sentinel'
$negativeBssAddress = Get-SymbolAddress $NegativeElf 'boot_test_bss_sentinel'

$positiveExit = Invoke-QemuCase `
    'boot-smoke' $SmokeElf $smokeBssAddress $true
$negativeExit = Invoke-QemuCase `
    'boot-negative' $NegativeElf $negativeBssAddress $false

Write-Host "ELF contract: PASS"
Write-Host "QEMU 4-hart boot smoke: PASS (exit $positiveExit)"
Write-Host "QEMU injected-failure test: PASS (observed exit $negativeExit)"
