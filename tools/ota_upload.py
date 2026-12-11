"""Installs firmware over Wi-Fi: pio run -t ota, or ota_upload.py <firmware.bin>. Also signs it for pio run -t upload.

The firmware is signed first (tools/sign.py), because a Buddy refuses an update without the maker's signature. Over USB
too: the firmware checks at startup that it carries a signature, to verify updates with, and stops if it doesn't.

The device password comes from ESPBUDDY_PASSWORD or the Mac keychain (an item called "espbuddy").
ESPBUDDY_HOST is the device's address, if it is not espbuddy.local.
"""
import base64
import json
import os
import subprocess
import sys
import time

try:
    Import("env")  # PlatformIO runs this file to learn about the target
    env.AddCustomTarget("ota", "$BUILD_DIR/${PROGNAME}.bin", '"$PYTHONEXE" "$PROJECT_DIR/tools/ota_upload.py" "$SOURCE"', title="Update over Wi-Fi")

    def sign_for_usb(source, target, env):
        import shutil
        sys.path.insert(0, os.path.join(env.subst("$PROJECT_DIR"), "tools"))
        from sign import sign
        firmware = env.subst("$BUILD_DIR/${PROGNAME}.bin")
        # In place, so that esptool writes the signed image; the next build makes a fresh one from the ELF.
        shutil.move(str(sign(firmware)), firmware)

    env.AddPreAction("upload", sign_for_usb)
except NameError:
    api = f"http://{os.environ.get('ESPBUDDY_HOST', 'espbuddy.local')}/api/"

    def curl(path, *more, secret=""):
        # macOS keeps Python off the local network, but not curl. The password goes through stdin, out of sight of other programs.
        r = subprocess.run(["curl", "-sS", "-K", "-", "-m", "180", *more, api + path], input=secret, capture_output=True, text=True)
        return json.loads(r.stdout) if r.returncode == 0 and r.stdout else {"error": {"message": r.stderr.strip() or "No answer"}}

    password = os.environ.get("ESPBUDDY_PASSWORD") or subprocess.run(
        ["security", "find-generic-password", "-s", "espbuddy", "-w"], capture_output=True, text=True).stdout.rstrip("\n")
    if not password:
        sys.exit('No device password. To store it: security add-generic-password -a espbuddy -s espbuddy -w')
    token = base64.b64encode(password.encode()).decode()
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from manifest import ORIGINAL_BOARD, describe
    from sign import sign
    # Another board's firmware would install and leave the display dark, so check before sending.
    _, _, image_board = describe(open(sys.argv[1], "rb").read())
    there = curl("info", "-m", "10")
    if "error" in there:
        sys.exit(there["error"]["message"])
    device_board = there.get("board", {}).get("id", ORIGINAL_BOARD)  # firmware before boards came is the original's
    if device_board != image_board:
        sys.exit(f"This firmware is for the {image_board} board, but {api} is a {device_board}. Build its own environment.")
    signed = sign(sys.argv[1])
    reply = curl("update", "-H", "Content-Type: application/octet-stream", "-H", "Expect:", "--data-binary", "@" + str(signed),
                 secret=f'header = "Authorization: Bearer {token}"\n')
    if "error" in reply:
        sys.exit(reply["error"]["message"])
    print("Sent. Waiting for the device to check it…", flush=True)
    time.sleep(4)
    for _ in range(60):
        info = curl("info", "-m", "5")
        if "error" not in info and not info["on_trial"]:
            break
        time.sleep(2)
    else:
        sys.exit("The device has not come back. Look at its display.")
    if info["build"] != reply["build"]:
        sys.exit("The new firmware did not start properly, so the device went back to the one before.")
    print("Updated to build", info["build"])
