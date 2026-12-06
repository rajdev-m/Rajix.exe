"""Run on the extracted app BEFORE publishing: python scan_for_secrets.py <path-to-sensitune-folder>
Needs: npm i -g @electron/asar  (to unpack resources/app.asar)"""
import os, re, sys, subprocess, tempfile
root = sys.argv[1]
asar = os.path.join(root, "resources", "app.asar")
tmp = tempfile.mkdtemp()
subprocess.run(["asar", "extract", asar, tmp], check=True, shell=(os.name == "nt"))
pats = {
 "discord token": r"[MNO][A-Za-z\d_-]{23,25}\.[\w-]{6}\.[\w-]{27,}",
 "generic key/secret": r"(?i)(api[_-]?key|secret|token|passw(or)?d|authorization)\s*[:=]\s*['\"][^'\"]{8,}",
 "private key": r"-----BEGIN [A-Z ]*PRIVATE KEY-----",
 "windows user path": r"(?i)C:\\Users\\[^\\\"']+",
 "email": r"[\w.+-]+@[\w-]+\.[\w.]+",
 "webhook url": r"https://(discord(app)?\.com/api/webhooks|hooks\.slack\.com)/\S+",
}
for dp, _, fs in os.walk(tmp):
    if "node_modules" in dp: continue
    for f in fs:
        p = os.path.join(dp, f)
        try: t = open(p, encoding="utf8", errors="ignore").read()
        except Exception: continue
        for name, rx in pats.items():
            for m in re.finditer(rx, t):
                print(f"[{name}] {os.path.relpath(p,tmp)}: {m.group(0)[:80]}")
print("done - review every hit above; also check for .env / config.json / license files in", tmp)
