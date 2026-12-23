# update-areos.ps1 - get the newest AREOS build from GitHub and start it in QEMU.
#
# Run it from PowerShell (no admin rights needed):
#     .\update-areos.ps1
# Options:
#     -NoRun      only download, don't start QEMU
#     -Preview    try the newest test build instead of the finished one
#     -Terminal   also show everything AREOS says as text in this window (for NVDA)
#     -PC         use the PC version even on an ARM laptop
#     -Slow       on ARM: don't use the real processor (try this if it won't start)
#     -WindowsQemu  use the Windows QEMU even if QEMU is installed in WSL
#     -Iso PATH   start a disc image you already have, don't download
#     -Repo NAME  another GitHub repository (default TechKnowlegist/areos)

param(
    [switch]$NoRun,
    [switch]$Preview,
    [switch]$Terminal,
    [switch]$PC,
    [switch]$Slow,
    [switch]$WindowsQemu,
    [string]$Iso,
    [string]$Repo = "TechKnowlegist/areos"
)

$ErrorActionPreference = "Stop"
$folder = Join-Path $env:LOCALAPPDATA "AREOS"
New-Item -ItemType Directory -Force -Path $folder | Out-Null

# Is this an ARM laptop (Snapdragon)? 12 is Windows' number for ARM64.
$arm = $false
if (-not $PC) {
    try { $arm = ((Get-CimInstance Win32_Processor | Select-Object -First 1).Architecture -eq 12) } catch { }
}
$image = if ($arm) { "areos-aarch64.iso" } else { "areos-x86_64.iso" }
$release = if ($Preview) { "preview" } else { "latest" }

if (-not $Iso) {
    $Iso = Join-Path $folder "$release-$image"
    $url = "https://github.com/$Repo/releases/download/$release/$image"
    Write-Host "Checking for the newest AREOS build..."
    # Only download when the build on GitHub is different from the one we have.
    $stampFile = Join-Path $folder "$release-$image.build.txt"
    $remote = $null
    try {
        $head = Invoke-WebRequest -Uri $url -Method Head -UseBasicParsing
        $remote = "$($head.Headers['ETag'])|$($head.Headers['Content-Length'])"
    } catch { }
    $local = if (Test-Path $stampFile) { Get-Content $stampFile -Raw } else { "" }
    if ((Test-Path $Iso) -and $remote -and ($remote.Trim() -eq $local.Trim())) {
        Write-Host "You already have the newest build."
    } else {
        Write-Host "Downloading..."
        $tmp = "$Iso.part"
        try {
            $ProgressPreference = "SilentlyContinue"
            Invoke-WebRequest -Uri $url -OutFile $tmp -UseBasicParsing
        } catch {
            Remove-Item $tmp -ErrorAction SilentlyContinue
            Write-Host ""
            Write-Host "There's no build to download yet."
            Write-Host "Either GitHub is still building it (give it a couple more minutes),"
            Write-Host "or the build failed. Check: https://github.com/$Repo/actions"
            exit 1
        }
        Move-Item -Force $tmp $Iso
        if ($remote) { Set-Content -Path $stampFile -Value $remote }
        Write-Host "Downloaded: $Iso"
    }
}

if ($NoRun) { Write-Host "Done."; exit 0 }

# AREOS's own disk: one file on this computer, where your AREOS documents,
# settings and saved games live. Downloading a new AREOS never touches it.
$disk = Join-Path $folder "areos-disk.img"
if (-not (Test-Path $disk)) {
    Write-Host "Making a 512 MB disk for AREOS: $disk"
    $blank = [System.IO.File]::Create($disk)
    $blank.SetLength(512MB)
    $blank.Close()
}
$diskArgs = @("-drive", "if=none,id=disk,format=raw,file=$disk", "-device", "virtio-blk-pci,drive=disk")

# ---- ARM laptops: AREOS for ARM, running on the real processor ----
if ($arm) {
    # There can be more than one QEMU on a computer. Look at all of them, and use
    # the first one that can run AREOS on the real processor ("whpx").
    $ErrorActionPreference = "Continue"
    $getQemu = @(
        "The best one comes from MSYS2. In a normal PowerShell, run these two:",
        "    winget install --id MSYS2.MSYS2 -e",
        "    C:\msys64\usr\bin\bash.exe -lc 'pacman -Sy --noconfirm mingw-w64-clang-aarch64-qemu'",
        "then run this again."
    )
    $places = @("C:\msys64\clangarm64\bin", "$env:ProgramFiles\qemu", "$env:LOCALAPPDATA\Programs\qemu", "${env:ProgramFiles(x86)}\qemu")
    $cmd = Get-Command qemu-system-aarch64.exe -ErrorAction SilentlyContinue
    if ($cmd) { $places += Split-Path $cmd.Source }
    $qemu = $null
    $fast = $false
    foreach ($dir in ($places | Select-Object -Unique)) {
        $try = Join-Path $dir "qemu-system-aarch64.exe"
        if (-not (Test-Path $try)) { continue }
        $version = (& $try --version 2>&1 | Select-Object -First 1 | Out-String).Trim()
        $accels = (& $try -accel help 2>&1 | Out-String)
        $has = $accels -match "(?m)^\s*whpx\s*$"
        if (-not $version) { $version = "didn't start (exit code $LASTEXITCODE)" }
        Write-Host "Found QEMU: $try"
        Write-Host "    $version, real processor: $(if ($has) { 'yes' } else { 'no' })"
        if (-not $qemu -or ($has -and -not $fast)) { $qemu = $try; $fast = $has }
    }
    if (-not $qemu) {
        Write-Host "QEMU for ARM isn't installed."
        $getQemu | ForEach-Object { Write-Host $_ }
        exit 1
    }
    if (-not $fast) {
        Write-Host "No QEMU here can use your real processor, so AREOS will be slow, or may not start."
        $getQemu | ForEach-Object { Write-Host $_ }
    }
    if ($Slow) { $fast = $false }

    $common = @("-m", "2G", "-bios", "edk2-aarch64-code.fd", "-cdrom", $Iso,
                "-device", "ramfb",
                "-device", "qemu-xhci", "-device", "usb-kbd",
                "-device", "virtio-keyboard-pci", "-device", "virtio-tablet-pci",
                "-rtc", "base=localtime", "-nic", "user,model=e1000", "-name", "AREOS") + $diskArgs
    # AREOS draws its own mouse pointer, so hide the Windows one over it.
    $screens = (& $qemu -display help 2>&1 | Out-String)
    if ($screens -match "(?m)^\s*gtk\s*$") { $common += @("-display", "gtk,show-cursor=off") }
    elseif ($screens -match "(?m)^\s*sdl\s*$") { $common += @("-display", "sdl,show-cursor=off") }
    $drivers = (& $qemu -audiodev help 2>&1 | Out-String)
    $audio = $null
    foreach ($name in @("dsound", "sdl")) {
        if ($drivers -match "(?m)^\s*$name\s*$") { $audio = $name; break }
    }
    if ($audio) { $common += @("-audiodev", "$audio,id=sound", "-device", "AC97,audiodev=sound") }
    else { Write-Host "No sound driver found in this QEMU, so AREOS will start without sound." }
    if ($Terminal) { $common += @("-serial", "stdio") }

    if ($fast) {
        Write-Host "Starting AREOS on your real processor..."
        $started = Get-Date
        & $qemu -M "virt,gic-version=3" -accel whpx -cpu host @common
        # If it gave up straight away, use the slower way instead.
        if ($LASTEXITCODE -eq 0 -or ((Get-Date) - $started).TotalSeconds -gt 15) { exit }
        Write-Host ""
        Write-Host "QEMU stopped straight away (exit code $LASTEXITCODE)."
        Write-Host "If Windows Hypervisor Platform is off, turn it on once from an"
        Write-Host "administrator PowerShell, then restart the laptop:"
        Write-Host "    dism /online /enable-feature /featurename:HypervisorPlatform /all"
        Write-Host "Starting the slower way for now..."
    } else {
        Write-Host "Starting AREOS..."
    }
    $started = Get-Date
    & $qemu -M "virt,gic-version=3" -accel tcg -cpu max @common
    $code = $LASTEXITCODE
    $seconds = [int]((Get-Date) - $started).TotalSeconds
    if ($code -ne 0) {
        Write-Host ""
        Write-Host "QEMU crashed after $seconds seconds (exit code $code). That's QEMU's fault, not yours."
        if (-not $fast) { $getQemu | ForEach-Object { Write-Host $_ } }
    }
    exit
}

# On a Snapdragon (ARM) laptop the Windows build of QEMU can crash, so if QEMU is
# installed inside WSL (Ubuntu), use that one: it runs natively and the window
# still opens on your Windows desktop.
if (-not $WindowsQemu -and (Get-Command wsl.exe -ErrorAction SilentlyContinue)) {
    $ErrorActionPreference = "Continue"
    wsl.exe -e sh -c "command -v qemu-system-x86_64" *> $null
    if ($LASTEXITCODE -eq 0) {
        # C:\Users\me\file.iso  ->  /mnt/c/Users/me/file.iso
        $full = (Resolve-Path $Iso).Path
        $linuxIso = "/mnt/" + $full.Substring(0, 1).ToLower() + $full.Substring(2).Replace("\", "/")
        $linuxDisk = "/mnt/" + $disk.Substring(0, 1).ToLower() + $disk.Substring(2).Replace("\", "/")
        $helpText = (wsl.exe -e qemu-system-x86_64 -audiodev help 2>&1 | Out-String)
        $wslArgs = @("-M", "q35", "-m", "2G", "-cdrom", $linuxIso, "-boot", "d",
                     "-rtc", "base=localtime", "-nic", "user,model=e1000", "-accel", "tcg",
                     "-drive", "if=none,id=disk,format=raw,file=$linuxDisk", "-device", "virtio-blk-pci,drive=disk")
        if ($helpText -match "(?m)^\s*pa\s*$") {
            $wslArgs += @("-audiodev", "pa,id=sound", "-device", "AC97,audiodev=sound")
        } else {
            Write-Host "No sound driver in WSL's QEMU, so AREOS will start without sound."
        }
        Write-Host "Starting AREOS (QEMU inside WSL)..."
        wsl.exe -e qemu-system-x86_64 @wslArgs
        exit
    }
    $ErrorActionPreference = "Stop"
}

# Find QEMU
$qemu = $null
$cmd = Get-Command qemu-system-x86_64.exe -ErrorAction SilentlyContinue
if ($cmd) { $qemu = $cmd.Source }
if (-not $qemu) {
    foreach ($dir in @("$env:ProgramFiles\qemu", "${env:ProgramFiles(x86)}\qemu", "$env:LOCALAPPDATA\Programs\qemu")) {
        $try = Join-Path $dir "qemu-system-x86_64.exe"
        if (Test-Path $try) { $qemu = $try; break }
    }
}
if (-not $qemu) {
    Write-Host "QEMU isn't installed. Install it once with:"
    Write-Host "    winget install SoftwareFreedomConservancy.QEMU"
    Write-Host "then close and reopen PowerShell and run this again."
    exit 1
}

Write-Host "Starting AREOS..."
# Pick a sound driver this QEMU has, so the screen reader can speak.
$drivers = (& $qemu -audiodev help 2>&1 | Out-String)
$audio = $null
foreach ($name in @("dsound", "wasapi", "sdl")) {
    if ($drivers -match "(?m)^\s*$name\s*$") { $audio = $name; break }
}
# The same settings the AREOS makefile uses.
$arguments = @(
    "-M", "q35",
    "-m", "2G",
    "-cdrom", $Iso,
    "-boot", "d",
    "-rtc", "base=localtime",
    "-nic", "user,model=e1000",
    "-accel", "tcg"
) + $diskArgs
if ($audio) {
    $arguments += @("-audiodev", "$audio,id=sound", "-device", "AC97,audiodev=sound")
} else {
    Write-Host "No sound driver found in this QEMU, so AREOS will start without sound."
}
& $qemu @arguments
