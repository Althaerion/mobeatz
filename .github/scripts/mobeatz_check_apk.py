#!/usr/bin/env python3
"""Checks that a built APK is Mobeatz and can be installed next to QZ.

Usage: mobeatz_check_apk.py APK --build-tools DIR [--version-code N]
"""
import argparse
import os
import subprocess
import sys
import zipfile

APP_ID = "app.mobeatz"
APP_NAME = "Mobeatz"
ABI = "arm64-v8a"
QZ_ID = "org.cagnulen.qdomyoszwift"
# Certificate of the Mobeatz signing key (public). A different one could not update an installed app.
CERT_SHA256 = "9ae37c213c2b9899f2b2dba8e81cc31dcffd1375e61b27ac3b93106565d8ae0b"

# Looks like a broadcast action, but is an extra of an explicit intent (Health Connect screen).
QZ_EXTRA = QZ_ID + ".healthconnect.PERMISSIONS"

SERVICE_TYPE_MICROPHONE = 0x80  # ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE


def qz_actions(dex):
    """Strings like org.cagnulen.qdomyoszwift.USB_PERMISSION. Broadcast actions end in an upper case
    name, unlike the classes of the Java namespace, which stays the one of QZ."""
    actions = set()
    for chunk in dex.split(b"\0"):
        start = chunk.find(QZ_ID.encode() + b".")
        if start >= 0:
            text = chunk[start:].decode("utf-8", "replace")
            name = text.split(".")[-1]
            if len(name) > 1 and name.isupper() and text != QZ_EXTRA:
                actions.add(text)
    return actions


def run(tool, *args):
    if os.name == "nt":
        tool += ".bat" if os.path.basename(tool) == "apksigner" else ".exe"
    result = subprocess.run([tool, *args], capture_output=True, text=True, encoding="utf-8", errors="replace")
    return result.stdout if result.returncode == 0 else "FAILED: " + result.stdout + result.stderr


def manifest_elements(xmltree):
    """(element name, {attribute: value}) for every element of an `aapt2 dump xmltree`."""
    elements = []
    for line in xmltree.splitlines():
        line = line.strip()
        if line.startswith("E: "):
            elements.append((line[3:].split(" ")[0], {}))
        elif line.startswith("A: ") and elements and '="' in line:
            name, value = line[3:].split('="', 1)
            elements[-1][1][name.split(":")[-1].split("(")[0]] = value.split('"')[0]
        elif line.startswith("A: ") and elements and "=0x" in line: # a number, like foregroundServiceType
            name, value = line[3:].split("=0x", 1)
            elements[-1][1][name.split(":")[-1].split("(")[0]] = int(value.split(" ")[0], 16)
    return elements


def microphone_problems(elements):
    """Musiktakt listens to the microphone or the phone, also behind another app. Without one of these Android refuses it."""
    problems = []
    permissions = [attrs.get("name") for tag, attrs in elements if tag == "uses-permission"]
    for name in ("RECORD_AUDIO", "FOREGROUND_SERVICE_MICROPHONE", "MODIFY_AUDIO_SETTINGS"):
        if "android.permission." + name not in permissions:
            problems.append("no permission " + name)
    # Its own service: the one of the training runs without the permission for the microphone
    services = [attrs.get("name", "") for tag, attrs in elements
                if tag == "service" and int(attrs.get("foregroundServiceType", 0)) & SERVICE_TYPE_MICROPHONE]
    if services != [QZ_ID + ".MicrophoneService"]:
        problems.append(f"services of the type microphone: {services}")
    return problems


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("apk")
    parser.add_argument("--build-tools", required=True)
    parser.add_argument("--version-code")
    args = parser.parse_args()
    aapt2 = os.path.join(args.build_tools, "aapt2")
    apksigner = os.path.join(args.build_tools, "apksigner")
    failures = []

    def check(what, ok, found):
        print(f"{'ok  ' if ok else 'FAIL'} {what}: {found}")
        if not ok:
            failures.append(what)

    badging = run(aapt2, "dump", "badging", args.apk).splitlines()

    def field(prefix, key):
        for line in badging:
            if line.startswith(prefix) and f"{key}='" in line:
                return line.split(f"{key}='", 1)[1].split("'")[0]
        return None

    app_id = field("package:", "name")
    check("app ID", app_id == APP_ID, app_id)
    names = [field("application:", "label"), field("launchable-activity:", "label")]
    check("name of app and launcher entry", names == [APP_NAME] * 2, names)
    version_code = field("package:", "versionCode")
    check("version code", version_code is not None and args.version_code in (None, version_code), version_code)
    check("not debuggable", "application-debuggable" not in badging, "application-debuggable" in badging)

    locales = [line for line in badging if line.startswith("locales:")]
    check("German resources", bool(locales) and "'de'" in locales[0], locales)

    elements = manifest_elements(run(aapt2, "dump", "xmltree", "--file", "AndroidManifest.xml", args.apk))
    # Android refuses to install an app whose providers or own permissions already belong to another one
    authorities = [a for tag, attrs in elements if tag == "provider"
                   for a in attrs.get("authorities", "").split(";")]
    check("provider authorities", bool(authorities) and all(a.startswith(APP_ID + ".") for a in authorities),
          authorities)
    permissions = [attrs.get("name", "") for tag, attrs in elements if tag == "permission"]
    check("own permissions", all(p.startswith(APP_ID + ".") for p in permissions), permissions)
    problems = microphone_problems(elements)
    check("microphone", not problems, problems or "permissions and service")
    targets = [attrs.get("targetPackage") for tag, attrs in elements if tag == "instrumentation"]
    check("test target packages", all(t == APP_ID for t in targets), targets)

    with zipfile.ZipFile(args.apk) as apk:
        files = apk.namelist()
        dex = [apk.read(f) for f in files if f.startswith("classes") and f.endswith(".dex")]
        abis = sorted({f.split("/")[1] for f in files if f.startswith("lib/")})
        check("architecture", abis == [ABI], abis)
        app_lib = f"lib/{ABI}/libqdomyos-zwift_{ABI}.so"
        # androiddeployqt can leave these out without an error, the app then crashes at the start
        missing = [f for f in (app_lib, f"lib/{ABI}/libQt5Core_{ABI}.so", "assets/android_rcc_bundle.rcc")
                   if f not in files]
        check("Qt runtime", not missing, f"missing: {missing}")
        native = apk.read(app_lib) if app_lib in files else b""

    actions = {action for d in dex for action in qz_actions(d)}
    check("no broadcast actions of QZ", bool(dex) and not actions, sorted(actions))
    check("no license check", bool(native) and b"licenseReply" not in native, b"licenseReply" in native)
    # Two apps cannot share a folder: each one is locked out of the files of the other
    shared = b"/QZ/\0" in native or any(b"primary:Documents/QZ\0" in d for d in dex)
    check("own documents folder", bool(native) and not shared, "Documents/QZ" if shared else "Documents/" + APP_NAME)

    certs = [line.split(": ")[1].strip() for line in run(apksigner, "verify", "--print-certs", args.apk).splitlines()
             if "certificate SHA-256 digest: " in line]
    check("signature", bool(certs) and set(certs) == {CERT_SHA256}, certs)

    if failures:
        print(f"{args.apk}: {len(failures)} checks failed: {', '.join(failures)}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
