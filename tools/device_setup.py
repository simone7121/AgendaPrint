"""USB provisioning for AgendaPrint firmware; credentials stay in memory.

Third-party imports are lazy so the printer desktop application and automatic
suite do not require Google libraries or a serial device.
"""
import argparse
import getpass
import json
from pathlib import Path
import sys
import time

SCOPE = "https://www.googleapis.com/auth/calendar.events.readonly"
TIMEZONE = "CET-1CEST,M3.5.0,M10.5.0/3"
MAX_LINE = 8192
MAX_REPLY = 256 * 1024
WORKSPACE = Path(__file__).resolve().parents[1]


class SetupError(Exception):
    """Only fixed, non-secret diagnostic strings belong in this exception."""


def make_configuration(*, wifi_ssid, wifi_password, oauth_client_id,
                       oauth_client_secret, refresh_token):
    fields = dict(wifi_ssid=wifi_ssid, wifi_password=wifi_password,
                  oauth_client_id=oauth_client_id, oauth_client_secret=oauth_client_secret,
                  refresh_token=refresh_token)
    for key, value in fields.items():
        if not isinstance(value, str) or "\x00" in value:
            raise SetupError("Configuration contains an invalid field.")
        size = len(value.encode("utf-8"))
        limit = 32 if key == "wifi_ssid" else 63 if key == "wifi_password" else 4096
        if size > limit or (not size and key != "wifi_password"):
            raise SetupError("Configuration field length is invalid.")
    return dict(fields, cmd="configure", calendar_id="primary", timezone=TIMEZONE,
                print_hour=7, print_minute=0)


def exchange(serial, payload, *, timeout=20):
    """Ignore boot logs and unrelated replies; never expose raw serial input."""
    wire = (json.dumps(payload, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
    if len(wire) > MAX_LINE:
        raise SetupError("Configuration exceeds the USB message limit.")
    if serial.write(wire) != len(wire):
        raise SetupError("USB write was incomplete; configuration was not confirmed.")
    serial.flush()
    deadline = time.monotonic() + timeout
    expected = payload["cmd"] if payload["cmd"] in ("status", "web_access") else "result"
    pending = bytearray()
    discard = False
    while time.monotonic() < deadline:
        chunk = serial.readline(MAX_LINE + 1)
        if not chunk:
            continue
        if discard:
            if chunk.endswith(b"\n"):
                discard = False
            continue
        if len(pending) + len(chunk) > MAX_REPLY:
            pending.clear()
            discard = not chunk.endswith(b"\n")
            continue
        pending.extend(chunk)
        if not pending.endswith(b"\n"):
            continue
        line = bytes(pending)
        pending.clear()
        try:
            reply = json.loads(line)
        except (ValueError, UnicodeError):
            continue
        if not isinstance(reply, dict) or reply.get("type") != expected:
            continue
        if expected == "result":
            if reply.get("cmd") != payload["cmd"]:
                continue
            if reply.get("ok") is not True:
                raise SetupError("Device rejected the command.")
        return reply
    raise SetupError("Timed out waiting for device confirmation; check USB and device status.")


def load_client_config(path, *, workspace=WORKSPACE):
    path = Path(path).resolve()
    workspace=Path(workspace).resolve()
    if path.is_relative_to(workspace) and not path.is_relative_to((workspace/'secrets').resolve()):
        raise SetupError("Google credentials must be outside the workspace or in its ignored secrets directory.")
    try:
        config = json.loads(path.read_text(encoding="utf-8"))
        desktop = config["installed"]
        if not all(isinstance(desktop.get(key), str) and desktop[key]
                   for key in ("client_id", "client_secret")):
            raise ValueError
        if desktop.get("auth_uri") != "https://accounts.google.com/o/oauth2/auth":
            raise ValueError
        if desktop.get("token_uri") != "https://oauth2.googleapis.com/token":
            raise ValueError
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        raise SetupError("Cannot read valid Google Desktop app credentials.") from None
    return config


def validate_credentials(credentials):
    granted = getattr(credentials, "granted_scopes", None)
    if isinstance(granted, str):
        granted = granted.split()
    token = getattr(credentials, "refresh_token", None)
    if not isinstance(token, str) or not token or not granted or set(granted) != {SCOPE}:
        raise SetupError("Google did not grant exactly read-only event access with a refresh token; reauthorize.")
    return token


def authorize(config, *, flow_class=None):
    if flow_class is None:
        from google_auth_oauthlib.flow import InstalledAppFlow
        flow_class = InstalledAppFlow
    flow = flow_class.from_client_config(config, scopes=[SCOPE], autogenerate_code_verifier=True)
    credentials = flow.run_local_server(
        host="127.0.0.1", port=0, open_browser=True, timeout_seconds=180,
        authorization_prompt_message=None, access_type="offline", prompt="consent",
        success_message="AgendaPrint authorization complete. You may close this window.")
    return validate_credentials(credentials)


def open_serial(port, *, serial_factory=None):
    if serial_factory is None:
        from serial import Serial
        serial_factory = Serial
    # Set inactive modem-control lines before open: avoid intentional EN/BOOT pulses.
    serial = serial_factory()
    serial.port = port
    serial.baudrate = 115200
    serial.timeout = 0.25
    serial.write_timeout = 5
    serial.dtr = False
    serial.rts = False
    serial.open()
    return serial


def main(argv=None):
    parser = argparse.ArgumentParser(description="Provision AgendaPrint over local USB; never saves tokens on this PC.")
    parser.add_argument("--port", required=True, help="USB UART port, for example COM4")
    parser.add_argument("--client-secrets", type=Path, help="External Google Desktop app JSON (configuration mode)")
    modes = parser.add_mutually_exclusive_group()
    for flag in ("status", "print", "print-test", "web-access"):
        modes.add_argument("--" + flag, action="store_true")
    args = parser.parse_args(argv)
    serial = None
    try:
        if args.status:
            payload = {"cmd": "status"}
        elif args.print:
            payload = {"cmd": "print", "force": True}
        elif args.print_test:
            payload = {"cmd": "print_test"}
        elif args.web_access:
            payload = {"cmd": "web_access"}
        else:
            if args.client_secrets is None:
                raise SetupError("Configuration requires --client-secrets outside the workspace.")
            config = load_client_config(args.client_secrets)
            ssid = input("Wi-Fi SSID: ")
            password = getpass.getpass("Wi-Fi password (empty for open network): ")
            refresh = authorize(config)
            desktop = config["installed"]
            payload = make_configuration(wifi_ssid=ssid, wifi_password=password,
                oauth_client_id=desktop["client_id"], oauth_client_secret=desktop["client_secret"],
                refresh_token=refresh)
        serial = open_serial(args.port)
        reply = exchange(serial, payload)
        if args.web_access:
            # The sole intentional secret display, requested explicitly over local USB.
            print("Web access: " + json.dumps({key: reply.get(key) for key in ("user", "password", "ip")}))
        elif args.status:
            print(json.dumps({key: reply.get(key) for key in ("configured", "wifi", "ip", "printer")}))
        elif payload["cmd"] == "configure":
            print("Configuration accepted. Device will reboot; use --status to check connectivity.")
        else:
            print("Print job accepted; physical printing is not yet confirmed.")
        return 0
    except SetupError as error:
        print(str(error), file=sys.stderr)
        return 1
    except (Exception, KeyboardInterrupt):
        # OAuth/serial exceptions can embed URLs, client secrets, tokens, or raw frames.
        print("Setup failed or was interrupted. Check dependencies, USB, and Google consent; no sensitive details displayed.", file=sys.stderr)
        return 1
    finally:
        if serial is not None:
            try:
                serial.close()
            except Exception:
                pass


if __name__ == "__main__":
    raise SystemExit(main())
