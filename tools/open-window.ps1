# Opens one Explorer window the way another program does (explorer.exe
# <folder>), as tools/live-stress.ps1 does, without changing any file.
# Used to reproduce the empty command bar (backlog C6).
param([string]$Folder = [Environment]::GetFolderPath('MyDocuments'))
Start-Process explorer.exe -ArgumentList "`"$Folder`""
