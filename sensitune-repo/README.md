# SensiTune (Rajix) – educational mouse sensitivity filter

Educational project showing a Windows KMDF **mouse filter driver** (`driver/`) that scales relative mouse
deltas (sensitivity, acceleration, Y multiplier) and an Electron app (`Rajix.exe`) that controls it.

> **For learning only.** Kernel drivers can freeze or disable mouse input if they fail.
> Test in a VM or on a machine with a second mouse/keyboard. Use at your own risk.
> Not for use in online games with anti-cheat – it may get your account banned.

## Download
Get the app from the **Releases** page (the exe is too large for the repo itself).

## Install steps (Windows 10/11 x64, Administrator)
This driver is **self-signed**, not Microsoft-signed, so Windows must be told to trust it:

1. Install the certificate: right-click `certificate/MouseFilterDriver.cer` → *Install Certificate* →
   *Local Machine* → place in **Trusted Root Certification Authorities** and **Trusted Publishers**.
   (Remove it afterwards via `certmgr.msc` if you stop using the driver.)
2. Enable test signing (Admin PowerShell), then reboot:
   `bcdedit /set testsigning on`
   Turn it off later with `bcdedit /set testsigning off`. Secure Boot must be disabled for this to work.
3. Run `Rajix.exe` as Administrator.

## Build the driver yourself
Visual Studio 2022 Build Tools + Windows Driver Kit, then:
`msbuild .\driver\MouseFilterDriver.vcxproj /p:Configuration=Debug /p:Platform=x64`

## Security note
Installing a root certificate lets whoever holds its private key sign software your PC will trust.
Only install it if you've reviewed the source, or better, build and sign the driver with your own certificate.
