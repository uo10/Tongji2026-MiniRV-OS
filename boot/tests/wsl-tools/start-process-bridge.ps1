function Start-Process {
  param(
    [string]$FilePath,
    [object[]]$ArgumentList,
    [string]$WindowStyle,
    [switch]$PassThru
  )

  $parameters = @{
    FilePath = $FilePath
    ArgumentList = $ArgumentList
  }
  if ($WindowStyle) {
    $parameters.WindowStyle = $WindowStyle
  }
  if ($PassThru) {
    $parameters.PassThru = $true
  }
  if ([IO.Path]::GetFileName($FilePath) -ieq 'wsl.exe') {
    # A fail-stop case terminates the preceding wsl.exe proxy forcibly.  Give
    # WSL a brief window to reap that proxy before starting the next QEMU;
    # otherwise long suites can observe a host-side exit 1 before QEMU starts.
    Start-Sleep -Milliseconds 200
    $translatedArguments = @($ArgumentList | ForEach-Object {
      if ($_ -match '^file:([A-Za-z]):/(.*)$') {
        "file:/mnt/$($Matches[1].ToLower())/$($Matches[2])"
      } else {
        $_
      }
    })
    $parameters.ArgumentList = @('-e', 'qemu-system-riscv64') +
        $translatedArguments
  }

  Microsoft.PowerShell.Management\Start-Process @parameters
}
