$ErrorActionPreference = 'Stop'

function Update-ZijingFiles($source, $destination) {
    $lockPath = Join-Path $destination 'ZijingIME.update.lock'
    $lock = [IO.FileStream]::new($lockPath, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::Write,
        [IO.FileShare]::None, 4096, [IO.FileOptions]::DeleteOnClose)
    $files = @()
    $suffix = [Guid]::NewGuid().ToString('N')
    try {
        $names = @('ZijingTableEditor.exe', 'ZijingIME.dll')
        if ([IO.File]::Exists((Join-Path $source 'ZijingSearch.tsv'))) { $names += 'ZijingSearch.tsv' }
        foreach ($name in $names) {
            $incoming = Join-Path $source $name
            $target = Join-Path $destination $name
            $incomingHash = (Get-FileHash -LiteralPath $incoming).Hash
            if ([IO.File]::Exists($target) -and (Get-FileHash -LiteralPath $target).Hash -eq $incomingHash) {
                continue
            }
            $file = @{
                Target = $target
                Staged = "$target.new.$suffix"
                Backup = "$target.old.$suffix"
                Saved = $false
                Installed = $false
            }
            $files += $file
            [IO.File]::Copy($incoming, $file.Staged)
        }

        foreach ($file in $files) {
            if ([IO.File]::Exists($file.Target)) {
                # Windows can rename a loaded image within the same directory.
                [IO.File]::Move($file.Target, $file.Backup)
                $file.Saved = $true
            }
            [IO.File]::Move($file.Staged, $file.Target)
            $file.Installed = $true
        }

        $sourceRoot = Split-Path -Parent (Split-Path -Parent $source)
        $installRoot = Split-Path -Parent (Split-Path -Parent $destination)
        $table = Join-Path $installRoot 'data\default.tsv'
        if (![IO.File]::Exists($table)) {
            $legacyTable = Join-Path $installRoot 'data\flypy.tsv'
            $tableSource = if ([IO.File]::Exists($legacyTable)) {
                $legacyTable
            } else {
                Join-Path $sourceRoot 'data\default.tsv'
            }
            [void][IO.Directory]::CreateDirectory((Split-Path -Parent $table))
            $stagedTable = "$table.new.$suffix"
            try {
                [IO.File]::Copy($tableSource, $stagedTable)
                [IO.File]::Move($stagedTable, $table)
            } catch [IO.IOException] {
                if (![IO.File]::Exists($table)) { throw }
            } finally {
                try { [IO.File]::Delete($stagedTable) }
                catch { Write-Warning "Could not remove $stagedTable. $($_.Exception.Message)" }
            }
        }
    } catch {
        $failure = $_
        for ($index = $files.Count - 1; $index -ge 0; --$index) {
            $file = $files[$index]
            try {
                if ($file.Installed) { [IO.File]::Move($file.Target, $file.Staged) }
                if ($file.Saved) { [IO.File]::Move($file.Backup, $file.Target) }
            } catch {
                Write-Warning "Could not restore $($file.Target). Backup: $($file.Backup). $($_.Exception.Message)"
            }
        }
        throw $failure
    } finally {
        foreach ($file in $files) {
            try { [IO.File]::Delete($file.Staged) }
            catch { Write-Warning "Could not remove $($file.Staged). $($_.Exception.Message)" }
        }
        $lock.Dispose()
    }
}

try {
    $registry = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine', 'Registry64')
    $key = $registry.OpenSubKey('SOFTWARE\Classes\CLSID\{6BE772BC-05D0-4BEB-9670-FFBC446F8D6B}\InprocServer32')
    $dll = if ($key) { $key.GetValue('') }
    if ($key) { $key.Dispose() }
    $registry.Dispose()
    if (!$dll -or [IO.Path]::GetFileName($dll) -ne 'ZijingIME.dll') {
        throw 'Zijing IME installation not found. For a first install, run windows\register.cmd.'
    }
    $destination = [IO.Path]::GetDirectoryName($dll)
    Update-ZijingFiles (Join-Path $PSScriptRoot 'build') $destination
    Write-Host "Zijing IME is up to date with this package in $destination"
    Write-Host 'Type oovv in Chinese mode to check the version loaded by an app.'
    Write-Host 'If an app still uses the previous version, reopen that app when convenient.'
} catch {
    Write-Host ("Update failed. " + $_.Exception.GetBaseException().Message)
    if ($_.Exception.GetBaseException() -is [UnauthorizedAccessException]) {
        Write-Host 'Run windows\update.cmd as administrator if the installation directory requires it.'
    }
    exit 1
}
