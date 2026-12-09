# Idempotent: (re)apply static names + D:\modding\s2names\names.tsv (if present) to the WRITABLE named project D:\modding\ghidra_26123434.
# Fails if the named project is busy (decompile run holds it).
$env:JAVA_HOME = 'C:\Program Files\Eclipse Adoptium\jdk-21.0.12.101-hotspot'
$env:GHIDRA_HEADLESS_MAXMEM = '24G'
$log = 'D:\modding\s2decomp\apply_names.log'
& 'D:\modding\tools\ghidra\ghidra_12.1.4_PUBLIC\support\analyzeHeadless.bat' 'D:\modding\ghidra_26123434' s2 `
    -process s2.exe -noanalysis -scriptPath 'D:\modding\ghidra_scripts' -postScript ApplyNames.java `
    'D:\modding\s2decomp\apply_names_summary.txt' 'D:\modding\s2decomp\static_names.tsv' 'D:\modding\s2names\names.tsv' *> $log
Select-String -Path $log -Pattern 'ApplyNames.java>|ERROR|Exception' | ForEach-Object { $_.Line }
