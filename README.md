# Rajix.exe
A Windows mouse sensitivity tool made of a KMDF mouse filter driver (driver/) and an Electron control app (Rajix.exe).

MAKE SURE Node.js is installed.

---

## ⚠️ DISCLAIMER – READ BEFORE USE

**This project is for EDUCATIONAL PURPOSES ONLY.**
It exists to show how a Windows mouse filter driver and a desktop control app work.

**USE IT AT YOUR OWN RISK.**

- The software is provided **"as is", without warranty of any kind**. The author is **not responsible** for any damage, data loss, system crash, boot problem, lost mouse/keyboard input, hardware issue, banned account or any other consequence of using it.
- It includes a **kernel-mode driver**. A faulty kernel driver can crash Windows (BSOD) or disable your mouse. **Test only in a virtual machine or on a spare PC**, and keep a second mouse/keyboard available.
- The driver is **self-signed** and is **NOT** Microsoft / WHQL certified. Using it requires installing a certificate and enabling Windows *test signing*, which **lowers your system security**.
- **Do NOT use it in online games or any software with anti-cheat.** It may be detected and can get your account banned. You are fully responsible for how you use it.
- Do not use it to break any law, any game's terms of service, or to gain an unfair advantage.
- Not affiliated with or endorsed by Microsoft, Electron, or any game company.

**If you do not accept these terms, do not download, build or run this project.**

---

## What it does

- `driver/` – KMDF filter that scales relative mouse movement (sensitivity, acceleration, Y multiplier). Absolute-position packets are left unchanged.
- `Rajix.exe` – Electron app used to control the driver settings.

## Download

Get the app from the **[Releases](../../releases)** page (the exe is too large for the repo itself). Compare the SHA-256 hash in the release notes with your download:

```powershell
Get-FileHash .\Rajix-v1.0.0-win-x64.zip
```

## Requirements

- Windows 10/11 x64
- Administrator rights
- Secure Boot **disabled** (needed for test signing)
-Press Win + R, type ms-settings:developers, and press Enter.
On For developers, turn Developer Mode on and confirm the prompt.
Run build.bat again.

## Installation (self-signed driver)

1. **Install the certificate.** Right-click `certificate/MouseFilterDriver.cer` → *Install Certificate* → *Local Machine* → place it in **Trusted Root Certification Authorities** and **Trusted Publishers**.
2. **Enable test signing** (Admin PowerShell), then reboot:
   ```powershell
   bcdedit /set testsigning on
   ```
3. Extract the release zip and run `Rajix.exe` **as Administrator**.

> Windows SmartScreen / antivirus may warn because the app is unsigned and installs a driver. That is expected for a self-signed educational build. Review the source before running it.

## Uninstall / undo everything

1. Close Rajix and remove the driver (Admin PowerShell):
   ```powershell
   pnputil /enum-drivers
   pnputil /delete-driver oemXX.inf /uninstall /force
   ```
   (replace `oemXX.inf` with the entry that lists the Rajix / MouseFilter driver)
2. Turn test signing off and reboot:
   ```powershell
   bcdedit /set testsigning off
   ```
3. Remove the certificate: open `certmgr.msc` / `certlm.msc` and delete **MouseFilterDriver Test** (and any Rajix certificate) from Trusted Root and Trusted Publishers.

If your mouse stops working, boot into Safe Mode and remove the driver, or use a second mouse / keyboard.

## Build the driver yourself

Visual Studio 2022 Build Tools + Windows Driver Kit (WDK):

```powershell
msbuild .\driver\MouseFilterDriver.vcxproj /p:Configuration=Debug /p:Platform=x64
```

The build produces an unsigned `.sys`. For real use, sign it with **your own** certificate instead of trusting someone else's.

## Security note

Installing a root certificate lets whoever holds its private key sign software that your PC will trust. Only install it if you reviewed the source. Safer: build and sign the driver with your own certificate.

## License

MIT – see `LICENSE`. The license does not remove the disclaimer above. Electron and Chromium license files are included with the app and must stay with it.

---

**Educational use only. Use at your own risk.**
