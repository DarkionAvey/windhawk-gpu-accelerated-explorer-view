# Captures Windhawk mod log lines (OutputDebugString) to a file until Esc is pressed.
# Close Windhawk's own log window first: only one debug-output listener can run.
param([string]$OutFile = (Join-Path $PSScriptRoot ("..\logs\" +(Get-Date -Format "yyyy-MM-dd_HH-mm-ss") + ".txt")), [string]$Filter = 'GPU')

Add-Type -TypeDefinition @'
using System; using System.IO; using System.Text; using System.Threading;
using System.Runtime.InteropServices; using System.IO.MemoryMappedFiles;
public static class DbWin {
    public static void Run(string path, string filter) {
        var ready = new EventWaitHandle(false, EventResetMode.AutoReset, "DBWIN_BUFFER_READY");
        var data = new EventWaitHandle(false, EventResetMode.AutoReset, "DBWIN_DATA_READY");
        using (var map = MemoryMappedFile.CreateOrOpen("DBWIN_BUFFER", 4096))
        using (var view = map.CreateViewAccessor(0, 4096))
        using (var w = new StreamWriter(path, true, new UTF8Encoding(false)) { AutoFlush = true }) {
            var buf = new byte[4092];
            ready.Set();
            while (true) {
                if (Console.KeyAvailable && Console.ReadKey(true).Key == ConsoleKey.Escape) return;
                if (!data.WaitOne(200)) continue;
                int pid = view.ReadInt32(0);
                view.ReadArray(4, buf, 0, buf.Length);
                int n = Array.IndexOf(buf, (byte)0); if (n < 0) n = buf.Length;
                string s = Encoding.Default.GetString(buf, 0, n).TrimEnd();
                if (filter.Length == 0 || s.IndexOf(filter, StringComparison.OrdinalIgnoreCase) >= 0)
                    w.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff") + " [" + pid + "] " + s);
                ready.Set();
            }
        }
    }
}
'@
$full = [IO.Path]::GetFullPath($OutFile)
New-Item -ItemType Directory -Force (Split-Path $full) | Out-Null
# Logs are disposable: each run clears the repository's own logs folder only.
$repoLogs = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\logs'))
if (Test-Path $repoLogs) { Get-ChildItem $repoLogs -Filter *.txt -File | Remove-Item -Force }
Write-Host "Logging to $full (press Esc to stop)"
[DbWin]::Run($full, $Filter)
