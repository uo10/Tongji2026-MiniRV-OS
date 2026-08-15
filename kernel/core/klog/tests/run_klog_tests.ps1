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
  [string]$DuplicateInitElf,

  [Parameter(Mandatory = $true)]
  [string]$InvalidLevelElf,

  [Parameter(Mandatory = $true)]
  [string]$UninitializedElf,

  [Parameter(Mandatory = $true)]
  [string]$PanicLockedElf
)

$ErrorActionPreference = 'Stop'

if ($env:MINIRV_WSL_START_PROCESS_BRIDGE) {
  . $env:MINIRV_WSL_START_PROCESS_BRIDGE
}
if ($env:MINIRV_WSL_START_PROCESS_BRIDGE) {
  $SerialDirectory = Join-Path $env:TEMP 'minirv-klog-tests'
} else {
  $SerialDirectory = [IO.Path]::GetFullPath(
      (Join-Path (Get-Location) 'build'))
}
New-Item -ItemType Directory -Force `
    -Path $SerialDirectory | Out-Null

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

function Assert-KlogSymbols {
  $productionNames = Get-DefinedNames $ProductionElf
  foreach ($symbol in @(
      'klog_system_init',
      'klog_set_level',
      'klog_get_level',
      'klog_log',
      'klog_vlog',
      'panic',
      'uart_put_char')) {
    if ($productionNames -notcontains $symbol) {
      throw "Missing production klog dependency: $symbol"
    }
  }
  Assert-NoUndefinedSymbols $ProductionElf

  foreach ($elf in @(
      $SmokeElf,
      $NegativeElf,
      $DuplicateInitElf,
      $InvalidLevelElf,
      $UninitializedElf,
      $PanicLockedElf)) {
    Assert-NoUndefinedSymbols $elf
  }
}

function Get-QemuArguments {
  param(
    [string]$Elf,
    [string]$SerialFile
  )

  $qemuSerialFile = $SerialFile.Replace('\', '/')
  return @(
    '-machine', 'virt',
    '-bios', 'none',
    '-kernel', $Elf,
    '-m', '128M',
    '-smp', '4',
    '-display', 'none',
    '-serial', "file:$qemuSerialFile",
    '-monitor', 'none',
    '-no-reboot'
  )
}

function Read-SerialOutput {
  param([string]$SerialFile)

  if (-not (Test-Path -LiteralPath $SerialFile)) {
    return ''
  }
  return Get-Content -LiteralPath $SerialFile -Raw
}

function Invoke-QemuCase {
  param(
    [string]$Name,
    [string]$Elf,
    [bool]$ExpectSuccess
  )

  $serialFile = Join-Path $SerialDirectory "$Name.serial.log"
  Remove-Item -LiteralPath $serialFile -Force -ErrorAction SilentlyContinue
  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList (Get-QemuArguments $Elf $serialFile) `
      -WindowStyle Hidden `
      -PassThru

  if (-not $process.WaitForExit(30000)) {
    Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
    throw "QEMU case '$Name' timed out."
  }
  $process.WaitForExit()
  $exitCode = $process.ExitCode
  $serial = Read-SerialOutput $serialFile
  if ($ExpectSuccess -and $exitCode -ne 0) {
    throw "QEMU case '$Name' failed with exit code $exitCode. Serial: $serial"
  }
  if (-not $ExpectSuccess -and $exitCode -eq 0) {
    throw "Negative QEMU case '$Name' unexpectedly passed."
  }
  return @{
    ExitCode = $exitCode
    Serial = $serial
  }
}

function Assert-SmokeSerial {
  param([string]$Serial)

  $formatLine = '[DEBUG] format c=Q s=mini d=-42 u=42 x=0000002a X=2A p=0x000000001234abcd pct=% i64=-9223372036854775807 u64=18446744073709551615 size=4096'
  foreach ($line in @(
      $formatLine,
      '[INFO] vlog value=77',
      '[WARN] visible warning 7',
      '[ERROR] klog smoke complete')) {
    if (-not $Serial.Contains($line)) {
      throw "Missing expected serial line: $line"
    }
  }
  if ($Serial.Contains('hidden-level-marker')) {
    throw 'Filtered log level unexpectedly reached UART.'
  }

  foreach ($hart in 0..3) {
    foreach ($sequence in 0..7) {
      $line = "[INFO] worker hart=$hart seq=$sequence"
      $count = ([regex]::Matches(
          $Serial,
          [regex]::Escape($line))).Count
      if ($count -ne 1) {
        throw "Expected one complete worker line '$line', found $count."
      }
    }
  }
}

function Assert-QemuPanic {
  param(
    [string]$Name,
    [string]$Elf,
    [string]$ExpectedText
  )

  $serialFile = Join-Path $SerialDirectory "$Name.serial.log"
  Remove-Item -LiteralPath $serialFile -Force -ErrorAction SilentlyContinue
  $process = Start-Process `
      -FilePath $Qemu `
      -ArgumentList (Get-QemuArguments $Elf $serialFile) `
      -WindowStyle Hidden `
      -PassThru

  try {
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    $serial = ''
    while ([DateTime]::UtcNow -lt $deadline) {
      Start-Sleep -Milliseconds 100
      $serial = Read-SerialOutput $serialFile
      if ($serial.Contains($ExpectedText)) {
        break
      }
      if ($process.HasExited) {
        throw "Panic case '$Name' exited with code $($process.ExitCode)."
      }
    }
    if (-not $serial.Contains($ExpectedText)) {
      throw "Panic case '$Name' did not print '$ExpectedText'. Serial: $serial"
    }
    if ($process.HasExited) {
      throw "Panic case '$Name' did not remain fail-stopped."
    }
  } finally {
    Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
  }
}

Assert-KlogSymbols

$positive = Invoke-QemuCase 'klog-smoke' $SmokeElf $true
Assert-SmokeSerial $positive.Serial
$negative = Invoke-QemuCase 'klog-negative' $NegativeElf $false
Assert-SmokeSerial $negative.Serial
Assert-QemuPanic 'klog-duplicate-init' $DuplicateInitElf '[PANIC] hart=0 invalid klog initialization'
Assert-QemuPanic 'klog-invalid-level' $InvalidLevelElf '[PANIC] hart=0 invalid klog initialization'
Assert-QemuPanic 'klog-uninitialized' $UninitializedElf '[PANIC] hart=0 invalid klog write'
Assert-QemuPanic 'klog-panic-locked' $PanicLockedElf '[PANIC] hart=0 held-lock panic value=7'

Write-Host 'Klog symbols, production UART linkage, and symbol closure: PASS'
Write-Host "QEMU formatting, level filtering, and 4-hart line serialization: PASS (exit $($positive.ExitCode))"
Write-Host "QEMU injected-failure reverse check: PASS (observed exit $($negative.ExitCode))"
Write-Host 'QEMU duplicate initialization panic: PASS'
Write-Host 'QEMU invalid level panic: PASS'
Write-Host 'QEMU uninitialized write panic: PASS'
Write-Host 'QEMU panic while holding a spinlock: PASS'
