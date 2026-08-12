param(
  [Parameter(Mandatory = $true)]
  [string]$Nm,

  [Parameter(Mandatory = $true)]
  [string]$CoreElf,

  [Parameter(Mandatory = $true)]
  [string]$IoObjectDirectory
)

$ErrorActionPreference = 'Stop'

$root = [IO.Path]::GetFullPath(
    (Join-Path $PSScriptRoot '..\..'))
$coreRoot = [IO.Path]::GetFullPath(
    (Join-Path $root 'kernel\core'))
$ioRoot = [IO.Path]::GetFullPath(
    (Join-Path $root 'kernel\io'))

function Invoke-CheckedTool {
  param(
    [string]$Tool,
    [string[]]$Arguments
  )

  $output = & $Tool @Arguments 2>&1
  if ($LASTEXITCODE -ne 0) {
    throw "$Tool failed: $($output -join [Environment]::NewLine)"
  }

  return @($output)
}

function Get-SymbolNames {
  param(
    [string]$File,
    [bool]$Undefined
  )

  $arguments = if ($Undefined) {
    @('-g', '-u', $File)
  } else {
    @('-g', '--defined-only', $File)
  }
  $output = Invoke-CheckedTool $Nm $arguments

  return @(
    $output | ForEach-Object {
      $fields = $_.Trim() -split '\s+'
      if ($fields.Length -gt 0 -and
          $fields[$fields.Length - 1].Length -gt 0) {
        $fields[$fields.Length - 1]
      }
    }
  )
}

function Add-Symbols {
  param(
    [System.Collections.Generic.HashSet[string]]$Set,
    [string[]]$Names
  )

  foreach ($name in $Names) {
    [void]$Set.Add($name)
  }
}

function Assert-RequiredSymbols {
  param(
    [System.Collections.Generic.HashSet[string]]$Names,
    [string[]]$Required,
    [string]$Owner
  )

  $missing = @(
    $Required | Where-Object { -not $Names.Contains($_) }
  )
  if ($missing.Count -ne 0) {
    throw "$Owner is missing required symbols: $($missing -join ', ')"
  }
}

function Test-PathWithin {
  param(
    [string]$Path,
    [string]$Parent
  )

  $prefix = $Parent.TrimEnd('\', '/') +
      [IO.Path]::DirectorySeparatorChar
  return $Path.StartsWith(
      $prefix,
      [StringComparison]::OrdinalIgnoreCase)
}

function Resolve-QuotedInclude {
  param(
    [IO.FileInfo]$Source,
    [string]$IncludePath
  )

  $candidate = if ($IncludePath -match '^(kernel|boot|user)/') {
    Join-Path $root $IncludePath
  } else {
    Join-Path $Source.DirectoryName $IncludePath
  }

  if (-not (Test-Path -LiteralPath $candidate -PathType Leaf)) {
    return $null
  }

  return [IO.Path]::GetFullPath($candidate)
}

function Assert-NoPrivateCrossIncludes {
  param(
    [string]$OwnerRoot,
    [string]$ForbiddenRoot,
    [string]$OwnerName
  )

  $violations = @()
  $sources = Get-ChildItem -LiteralPath $OwnerRoot -Recurse -File |
      Where-Object { $_.Extension -in @('.c', '.h', '.S') }

  foreach ($source in $sources) {
    foreach ($line in Get-Content -LiteralPath $source.FullName) {
      if ($line -notmatch '^\s*#\s*include\s*"([^"]+)"') {
        continue
      }

      $resolved = Resolve-QuotedInclude $source $Matches[1]
      if ($null -ne $resolved -and
          (Test-PathWithin $resolved $ForbiddenRoot)) {
        $violations += "$($source.FullName): $line"
      }
    }
  }

  if ($violations.Count -ne 0) {
    throw "$OwnerName contains private cross-includes: $($violations -join '; ')"
  }
}

function Assert-NoTemporaryExterns {
  $violations = @()
  $allowedAssemblySymbols = @(
    'user_trap_vector',
    'user_trap_return_asm'
  )
  foreach ($directory in @(
      (Join-Path $root 'boot'),
      $coreRoot,
      $ioRoot)) {
    $sources = Get-ChildItem -LiteralPath $directory -Recurse -File |
        Where-Object {
          $_.Extension -eq '.c' -and
          $_.FullName -notmatch '[\\/]tests[\\/]'
        }
    foreach ($source in $sources) {
      $matches = Select-String -LiteralPath $source.FullName -Pattern '^\s*extern\s+'
      foreach ($match in $matches) {
        $allowed = $false
        foreach ($symbol in $allowedAssemblySymbols) {
          if ($match.Line -match "\b$symbol\s*\(") {
            $allowed = $true
            break
          }
        }
        if (-not $allowed) {
          $violations += "$($source.FullName):$($match.LineNumber)"
        }
      }
    }
  }

  if ($violations.Count -ne 0) {
    throw "Temporary extern declarations found: $($violations -join ', ')"
  }
}

if (-not (Test-Path -LiteralPath $CoreElf -PathType Leaf)) {
  throw "Core ELF not found: $CoreElf"
}
if (-not (Test-Path -LiteralPath $IoObjectDirectory -PathType Container)) {
  throw "I/O object directory not found: $IoObjectDirectory"
}
if (Test-Path -LiteralPath (
    Join-Path $root 'kernel\kernel_build_helper.h')) {
  throw 'Transitional kernel_build_helper.h must not exist.'
}

$requiredObjects = @(
  'uart.o',
  'console.o',
  'virtio_blk.o',
  'buffer_cache.o',
  'superblock.o',
  'bitmap.o',
  'inode.o',
  'directory.o',
  'path.o',
  'pipe.o',
  'file.o',
  'namespace.o',
  'process_io.o',
  'file_syscalls.o'
)
$ioObjects = @(
  $requiredObjects | ForEach-Object {
    $path = Join-Path $IoObjectDirectory $_
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
      throw "Missing I/O production object: $path"
    }
    [IO.Path]::GetFullPath($path)
  }
)

$coreDefined = [System.Collections.Generic.HashSet[string]]::new(
    [StringComparer]::Ordinal)
$ioDefined = [System.Collections.Generic.HashSet[string]]::new(
    [StringComparer]::Ordinal)
$ioUndefined = [System.Collections.Generic.HashSet[string]]::new(
    [StringComparer]::Ordinal)

Add-Symbols $coreDefined (Get-SymbolNames $CoreElf $false)
foreach ($object in $ioObjects) {
  Add-Symbols $ioDefined (Get-SymbolNames $object $false)
  Add-Symbols $ioUndefined (Get-SymbolNames $object $true)
}

$coreUndefined = @(Get-SymbolNames $CoreElf $true)
if ($coreUndefined.Count -ne 0) {
  throw "Integrated production ELF has unresolved symbols: $($coreUndefined -join ', ')"
}

$available = [System.Collections.Generic.HashSet[string]]::new(
    $coreDefined,
    [StringComparer]::Ordinal)
Add-Symbols $available @($ioDefined)
$unresolved = @(
  $ioUndefined | Where-Object { -not $available.Contains($_) } |
      Sort-Object
)
if ($unresolved.Count -ne 0) {
  throw "Unresolved B production dependencies: $($unresolved -join ', ')"
}

Assert-RequiredSymbols $coreDefined @(
  'memory_system_init',
  'page_alloc',
  'page_free',
  'memory_total_pages',
  'memory_free_pages',
  'address_space_create',
  'address_space_destroy',
  'copy_from_user',
  'copy_to_user',
  'copy_string_from_user',
  'spinlock_init',
  'spinlock_acquire',
  'spinlock_release',
  'spinlock_holding',
  'sleeplock_init',
  'sleeplock_acquire',
  'sleeplock_release',
  'process_system_init',
  'process_current',
  'process_current_address_space',
  'process_current_io',
  'process_current_id',
  'process_sleep',
  'process_wakeup',
  'process_fork',
  'process_exec_syscall',
  'process_syscalls_register',
  'process_exit',
  'process_wait',
  'scheduler_system_init',
  'scheduler_run',
  'scheduler_yield',
  'trap_system_init',
  'trap_cpu_init',
  'trap_handle_user',
  'trap_handle_kernel',
  'trap_return_to_user',
  'syscall_system_init',
  'syscall_dispatch',
  'syscall_register',
  'syscall_get_i32',
  'syscall_get_address',
  'syscall_get_string'
) 'A core ELF'

Assert-RequiredSymbols $ioDefined @(
  'uart_init_early',
  'uart_put_char',
  'console_system_init',
  'console_read',
  'console_write',
  'block_device_system_init',
  'block_device_capacity_blocks',
  'block_device_read',
  'block_device_write',
  'buffer_cache_system_init',
  'filesystem_init_early',
  'filesystem_init_late',
  'vfs_open_kernel',
  'vfs_read_at',
  'vfs_close_kernel',
  'process_io_create',
  'process_io_clone',
  'process_io_destroy',
  'process_io_install_file',
  'process_io_acquire_file',
  'process_io_close_file',
  'file_syscalls_register'
) 'B I/O objects'

foreach ($deferred in @(
    'process_create_first_user')) {
  if ($coreDefined.Contains($deferred)) {
    throw "Deferred A interface unexpectedly has a production definition: $deferred"
  }
}

Assert-NoPrivateCrossIncludes $coreRoot $ioRoot 'A core'
Assert-NoPrivateCrossIncludes $ioRoot $coreRoot 'B I/O'
Assert-NoTemporaryExterns

$conflictMarkers = Get-ChildItem -LiteralPath $root -Recurse -File |
    Where-Object {
      $_.FullName -notmatch '[\\/]\.git[\\/]' -and
      $_.FullName -notmatch '[\\/]build[\\/]'
    } |
    Select-String -Pattern '^(<<<<<<< |>>>>>>> |=======$)'
if ($conflictMarkers.Count -ne 0) {
  throw 'Unresolved merge conflict markers remain in the repository.'
}

Write-Host 'A/B integrated production link and symbol closure: PASS'
Write-Host 'A/B required interface ownership: PASS'
Write-Host 'Private include and temporary extern boundaries: PASS'
Write-Host 'Transitional helper and conflict-marker audit: PASS'
