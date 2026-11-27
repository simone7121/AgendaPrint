"""Simulated USB/OAuth tests: no device, network, or third-party SDK required."""
import json
from types import SimpleNamespace

import pytest

from tools import device_setup as setup


class SerialFake:
    def __init__(self, lines=()):
        self.lines = iter(lines)
        self.written = b""

    def write(self, data):
        self.written += data
        return len(data)

    def flush(self):
        pass

    def readline(self, size):
        return next(self.lines, b"")


def config(**overrides):
    return dict(wifi_ssid="Home", wifi_password="secret", oauth_client_id="client",
                oauth_client_secret="client-secret", refresh_token="refresh", **overrides)


def test_configuration_serialization_and_boot_noise():
    serial = SerialFake([b"ESP-ROM boot log\n", b"not json\n", b"[]\n",
                         b'{"type":"result","cmd":"print","ok":true}\n',
                         b'{"type":"result","cmd":"configure","ok":true}\n'])
    payload = setup.make_configuration(**config())
    assert setup.exchange(serial, payload)["ok"] is True
    sent = json.loads(serial.written)
    assert sent == dict(config(), cmd="configure", calendar_id="primary",
                        timezone=setup.TIMEZONE, print_hour=7, print_minute=0)
    assert serial.written.endswith(b"\n")


@pytest.mark.parametrize("key,value", [("wifi_ssid", ""), ("wifi_ssid", "é" * 17),
    ("wifi_password", "é" * 32), ("refresh_token", ""),
    ("oauth_client_id", ""), ("oauth_client_secret", ""), ("wifi_ssid", "a\x00b")])
def test_configuration_rejects_invalid_values_without_disclosing_them(key, value):
    args = config()
    args[key] = value
    with pytest.raises(setup.SetupError) as error:
        setup.make_configuration(**args)
    assert "client-secret" not in str(error.value)


def test_wire_limit_and_timeout_and_negative_ack_are_safe():
    with pytest.raises(setup.SetupError):
        setup.exchange(SerialFake(), {"cmd": "configure", "data": "x" * 8192})
    with pytest.raises(setup.SetupError, match="Timed out"):
        setup.exchange(SerialFake(), {"cmd": "status"}, timeout=0)
    with pytest.raises(setup.SetupError) as error:
        setup.exchange(SerialFake([b'{"type":"result","cmd":"print","ok":false,"error":"TOKEN"}\n']),
                       {"cmd": "print", "force": True})
    assert "TOKEN" not in str(error.value)


def test_reads_status_and_explicit_web_credentials():
    for command, reply in [("status", {"type": "status", "configured": False}),
                            ("web_access", {"type": "web_access", "user": "admin", "password": "local"})]:
        assert setup.exchange(SerialFake([json.dumps(reply).encode() + b"\n"]),
                              {"cmd": command}) == reply

def test_usb_confirmation_reassembles_partial_lines():
    serial=SerialFake([b'{"type":"result","cmd":"print",',b'"ok":true}',b'\n'])
    assert setup.exchange(serial,{'cmd':'print','force':True},timeout=.02)['ok'] is True

def test_usb_oversized_fragmented_noise_does_not_consume_next_reply():
    serial=SerialFake([b'x'*8192]*33+[b'\n',b'{"type":"result","cmd":"print","ok":true}\n'])
    assert setup.exchange(serial,{'cmd':'print','force':True},timeout=.02)['ok'] is True

def test_large_diagnostic_reply_is_not_limited_by_configuration_frame_size():
    reply={'type':'status','events':[{'title':'a'*150,'id':str(i)} for i in range(70)]}
    wire=json.dumps(reply).encode()+b'\n'
    assert len(wire)>8192
    serial=SerialFake([wire[i:i+2000] for i in range(0,len(wire),2000)])
    assert len(setup.exchange(serial,{'cmd':'status'},timeout=.02)['events'])==70


def test_oauth_requires_external_desktop_file_and_exact_grant(tmp_path):
    with pytest.raises(setup.SetupError):
        setup.load_client_config(tmp_path / "client.json", workspace=tmp_path)
    external = tmp_path / "outside.json"
    external.write_text(json.dumps({"web": {}}))
    with pytest.raises(setup.SetupError):
        setup.load_client_config(external, workspace=tmp_path / "repo")
    for refresh, scopes in [(None, [setup.SCOPE]), ("token", []),
                            ("token", [setup.SCOPE, "extra"])]:
        credentials = SimpleNamespace(refresh_token=refresh, granted_scopes=scopes, scopes=[setup.SCOPE])
        with pytest.raises(setup.SetupError):
            setup.validate_credentials(credentials)
    assert setup.validate_credentials(SimpleNamespace(refresh_token="token", granted_scopes=[setup.SCOPE])) == "token"

def test_explicit_secrets_directory_accepts_desktop_json(tmp_path):
    workspace=tmp_path/'project';secrets=workspace/'secrets';secrets.mkdir(parents=True)
    client={'installed':{'client_id':'client','client_secret':'secret','auth_uri':'https://accounts.google.com/o/oauth2/auth','token_uri':'https://oauth2.googleapis.com/token'}}
    path=secrets/'client.json';path.write_text(json.dumps(client))
    assert setup.load_client_config(path,workspace=workspace)==client


def test_oauth_loopback_uses_pkce_offline_consent(monkeypatch):
    calls = {}
    class Flow:
        @classmethod
        def from_client_config(cls, config, **kwargs):
            calls["factory"] = kwargs
            return cls()
        def run_local_server(self, **kwargs):
            calls["server"] = kwargs
            return SimpleNamespace(refresh_token="refresh", granted_scopes=[setup.SCOPE])
    assert setup.authorize({}, flow_class=Flow) == "refresh"
    assert calls["factory"]["autogenerate_code_verifier"] is True
    assert calls["factory"]["scopes"] == [setup.SCOPE]
    assert calls["server"]["access_type"] == "offline"
    assert calls["server"]["prompt"] == "consent"
    assert calls["server"]["host"] == "127.0.0.1"
    assert calls["server"]["authorization_prompt_message"] is None


def test_serial_open_sets_control_lines_before_open():
    events = []
    class Port:
        def __setattr__(self, key, value):
            events.append((key, value))
            object.__setattr__(self, key, value)
        def open(self):
            events.append(("open", self.port))
    port = setup.open_serial("COM4", serial_factory=Port)
    assert events.index(("dtr", False)) < events.index(("open", "COM4"))
    assert events.index(("rts", False)) < events.index(("open", "COM4"))
    assert port.baudrate == 115200


def test_cli_status_redacts_extra_device_fields(monkeypatch, capsys):
    serial = SerialFake([b'{"type":"status","configured":true,"wifi":false,"ip":"","printer":false,"refresh_token":"TOKEN"}\n'])
    serial.close = lambda: None
    monkeypatch.setattr(setup, "open_serial", lambda port: serial)
    assert setup.main(["--port", "COM4", "--status"]) == 0
    assert "TOKEN" not in capsys.readouterr().out


def test_cli_does_not_echo_exception_payload(monkeypatch, capsys):
    def fail(port):
        raise RuntimeError("refresh_token=SUPERSECRET")
    monkeypatch.setattr(setup, "open_serial", fail)
    assert setup.main(["--port", "COM4", "--status"]) == 1
    captured = capsys.readouterr()
    assert "SUPERSECRET" not in captured.out + captured.err


@pytest.mark.parametrize("flag,command", [("--print", "print"), ("--print-test", "print_test"),
                                           ("--web-access", "web_access")])
def test_cli_commands_and_explicit_web_password(monkeypatch, capsys, flag, command):
    reply = ({"type": "web_access", "user": "admin", "password": "explicit-local-password", "ip": "192.0.2.1"}
             if command == "web_access" else {"type": "result", "cmd": command, "ok": True})
    serial = SerialFake([json.dumps(reply).encode() + b"\n"])
    serial.close = lambda: None
    monkeypatch.setattr(setup, "open_serial", lambda port: serial)
    assert setup.main(["--port", "COM4", flag]) == 0
    sent = json.loads(serial.written)
    assert sent == ({"cmd": "print", "force": True} if command == "print" else {"cmd": command})
    assert ("explicit-local-password" in capsys.readouterr().out) == (command == "web_access")


def test_cli_configuration_uses_prompts_and_never_prints_secrets(monkeypatch, capsys, tmp_path):
    client = {"installed": {"client_id": "client", "client_secret": "CLIENTSECRET"}}
    monkeypatch.setattr(setup, "load_client_config", lambda path: client)
    monkeypatch.setattr(setup, "authorize", lambda config: "REFRESHTOKEN")
    monkeypatch.setattr("builtins.input", lambda prompt: "Home")
    monkeypatch.setattr(setup.getpass, "getpass", lambda prompt: "WIFIPASSWORD")
    serial = SerialFake([b'{"type":"result","cmd":"configure","ok":true}\n'])
    serial.close = lambda: None
    monkeypatch.setattr(setup, "open_serial", lambda port: serial)
    assert setup.main(["--port", "COM4", "--client-secrets", str(tmp_path / "external.json")]) == 0
    sent = json.loads(serial.written)
    assert sent["refresh_token"] == "REFRESHTOKEN"
    assert sent["wifi_password"] == "WIFIPASSWORD"
    output = capsys.readouterr()
    for secret in ("CLIENTSECRET", "REFRESHTOKEN", "WIFIPASSWORD"):
        assert secret not in output.out + output.err


def test_external_desktop_config_loads_and_rejects_untrusted_endpoints(tmp_path):
    path = tmp_path / "client.json"
    client = {"installed": {"client_id": "client", "client_secret": "secret",
        "auth_uri": "https://accounts.google.com/o/oauth2/auth",
        "token_uri": "https://oauth2.googleapis.com/token"}}
    path.write_text(json.dumps(client))
    assert setup.load_client_config(path, workspace=tmp_path / "repo") == client
    client["installed"]["token_uri"] = "https://untrusted.example/token"
    path.write_text(json.dumps(client))
    with pytest.raises(setup.SetupError):
        setup.load_client_config(path, workspace=tmp_path / "repo")
