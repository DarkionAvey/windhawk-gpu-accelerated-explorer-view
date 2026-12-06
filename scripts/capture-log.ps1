# Captures Windhawk mod log lines (OutputDebugString) to a file until Esc is pressed.
# Close Windhawk's own log window first: only one debug-output listener can run.
param([string]$OutFile = (Join-Path $PSScriptRoot ("..\logs\" +(Get-Date -Format "yyyy-MM-dd_HH-mm-ss") + ".txt")), [string]$Filter = 'GPU')

Add-Type -TypeDefinition @'
using System; using System.IO; using System.Text; using System.Threading;
using System.Collections.Concurrent; using System.IO.MemoryMappedFiles;
public static class DbWin {
    // Every OutputDebugString caller on the machine waits for BUFFER_READY, so
    // the listener only copies the message and releases the buffer; decoding,
    // filtering and disk writes run on a writer thread with a buffered file.
    struct Message { public DateTime At; public int Pid; public byte[] Bytes; }
    public static void Run(string path, string filter) {
        var ready = new EventWaitHandle(false, EventResetMode.AutoReset, "DBWIN_BUFFER_READY");
        var data = new EventWaitHandle(false, EventResetMode.AutoReset, "DBWIN_DATA_READY");
        var queue = new BlockingCollection<Message>();
        var writer = new Thread(() => {
            using (var w = new StreamWriter(path, true, new UTF8Encoding(false), 1 << 20)) {
                Message m;
                while (true) {
                    if (!queue.TryTake(out m)) {
                        w.Flush(); // Caught up: the file is current while idle.
                        try { m = queue.Take(); } catch (InvalidOperationException) { break; }
                    }
                    int n = Array.IndexOf(m.Bytes, (byte)0); if (n < 0) n = m.Bytes.Length;
                    string s = Encoding.Default.GetString(m.Bytes, 0, n).TrimEnd();
                    if (filter.Length == 0 || s.IndexOf(filter, StringComparison.OrdinalIgnoreCase) >= 0)
                        w.WriteLine(m.At.ToString("HH:mm:ss.fff") + " [" + m.Pid + "] " + s);
                }
            }
        });
        writer.Start();
        try {
            using (var map = MemoryMappedFile.CreateOrOpen("DBWIN_BUFFER", 4096))
            using (var view = map.CreateViewAccessor(0, 4096)) {
                ready.Set();
                while (true) {
                    if (Console.KeyAvailable && Console.ReadKey(true).Key == ConsoleKey.Escape) return;
                    if (!data.WaitOne(200)) continue;
                    var m = new Message { At = DateTime.Now, Pid = view.ReadInt32(0), Bytes = new byte[4092] };
                    view.ReadArray(4, m.Bytes, 0, m.Bytes.Length);
                    ready.Set();
                    queue.Add(m);
                }
            }
        } finally {
            queue.CompleteAdding();
            writer.Join(); // Everything received is written before exit.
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
