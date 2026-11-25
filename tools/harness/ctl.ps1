# Sends one or more command lines to the running test game's control pipe (MKW_CTL=mkwctl).
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Lines)
$pipe = New-Object System.IO.Pipes.NamedPipeClientStream('.', 'mkwctl', [System.IO.Pipes.PipeDirection]::Out)
$pipe.Connect(5000)
$w = New-Object System.IO.StreamWriter($pipe)
$w.AutoFlush = $true
foreach ($l in $Lines) { $w.WriteLine($l) }
$w.Dispose()
$pipe.Dispose()
