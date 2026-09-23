"""Offline regression tests: curl/ssh are replaced; no server is contacted."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "<legacy-tool>-api.sh"
MOCK = r'''#!/usr/bin/env python3
import json, os, pathlib, stat, sys
root = pathlib.Path(os.environ["MOCK_ROOT"])
args = sys.argv[1:]
name = pathlib.Path(sys.argv[0]).name
record = {"tool": name, "args": args}
if name == "jq":
    with (root / "argv.jsonl").open("a") as f:
        f.write(json.dumps(record) + "\n")
    os.execv(os.environ["REAL_JQ"], [os.environ["REAL_JQ"], *args])
if name == "ssh":
    with (root / "argv.jsonl").open("a") as f:
        f.write(json.dumps(record) + "\n")
    print("test-password", end="")
    sys.exit(0)
config_path = pathlib.Path(args[args.index("--config") + 1])
config = config_path.read_text()
url = next(line[7:-1] for line in config.splitlines() if line.startswith('url = "'))
body_path = pathlib.Path(args[args.index("--data-binary") + 1][1:])
record.update(url=url, body=json.loads(body_path.read_text()), config=config,
              file_modes=[stat.S_IMODE(p.stat().st_mode) for p in (body_path, config_path)],
              dir_mode=stat.S_IMODE(config_path.parent.stat().st_mode))
with (root / "requests.jsonl").open("a") as f:
    f.write(json.dumps(record) + "\n")
queue_file = root / "queue.json"
queue = json.loads(queue_file.read_text())
if not queue:
    print("unexpected mock request", file=sys.stderr)
    sys.exit(97)
reply = queue.pop(0)
queue_file.write_text(json.dumps(queue))
if "expect" in reply and not url.endswith(reply["expect"]):
    print("wrong mock route", file=sys.stderr)
    sys.exit(98)
body = reply.get("body", {})
output = body if isinstance(body, str) else json.dumps(body)
pathlib.Path(args[args.index("--output") + 1]).write_text(output)
print(reply.get("status", 200), end="")
sys.exit(reply.get("exit", 0))
'''


def login_reply(token="header.payload.signature"):
    return {"expect": "/auth/login/LoginLocalUser", "body": {"data": {"jwt": token}}}


@unittest.skipUnless(shutil.which("jq") and shutil.which("curl") and shutil.which("sha256sum"),
                     "requires jq, curl and sha256sum")
class ApiTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="<legacy-tool> tests ")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        for name in ("curl", "ssh", "jq"):
            target = self.bin / name
            target.write_text(MOCK)
            target.chmod(0o755)
        self.tmp = self.root / "tmp"
        self.tmp.mkdir()
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("<LEGACY_TOOL>_")}
        self.env.update(PATH=f"{self.bin}:{os.environ['PATH']}", MOCK_ROOT=str(self.root),
                        REAL_JQ=shutil.which("jq"), HOME=str(self.root), TMPDIR=str(self.tmp),
                        XDG_CACHE_HOME=str(self.root / "cache"), <LEGACY_TOOL>_PASSWORD="test-password")

    def records(self, name="requests"):
        path = self.root / f"{name}.jsonl"
        return [json.loads(line) for line in path.read_text().splitlines()] if path.exists() else []

    def run_api(self, *args, replies=(), env=None):
        (self.root / "queue.json").write_text(json.dumps(replies))
        result = subprocess.run(["bash", str(SCRIPT), *args], env=self.env | (env or {}),
                                capture_output=True, text=True, timeout=15)
        self.assertEqual(list(self.tmp.iterdir()), [], "temporary credentials leaked")
        return result

    def test_help_and_bad_arguments_do_not_authenticate(self):
        result = self.run_api("--help")
        self.assertEqual(result.returncode, 0)
        for args in (("deploy",), ("health", "extra"), ("logs", "x", "0"),
                     ("clogs", "x", "-1"), ("clogs", "x", "1.5"),
                     ("call", "bad", "Op"), ("call", "read", "../Op"),
                     ("call", "read", "Op", "[]"), ("call", "read", "Op", "{"),
                     ("call", "read", "Op", ""), ("call", "read", "Op", "{} {}")):
            with self.subTest(args=args):
                self.assertNotEqual(self.run_api(*args).returncode, 0)
        self.assertEqual(self.records(), [])

    def test_reject_config_injection_before_login(self):
        for value in ('http://host/"\nheader = "evil', "http://user:secret@host", "ftp://host"):
            self.assertNotEqual(self.run_api("health", env={"<LEGACY_TOOL>_URL": value}).returncode, 0)
        self.assertEqual(self.records(), [])

    def test_credentials_private_no_secret_argv_and_cache_reused(self):
        secret = 'p"a\\ss\nword'
        result = self.run_api("call", "read", "ListServers", replies=[login_reply(), {"body": []}],
                              env={"<LEGACY_TOOL>_PASSWORD": secret})
        self.assertEqual(result.returncode, 0, result.stderr)
        requests = self.records()
        self.assertEqual(requests[0]["body"]["password"], secret)
        for request in requests:
            self.assertEqual(request["file_modes"], [0o600, 0o600])
            self.assertEqual(request["dir_mode"], 0o700)
            self.assertEqual(request["args"][0], "-q")
        for record in requests + self.records("argv"):
            self.assertNotIn(secret, " ".join(record["args"]))
            self.assertNotIn("header.payload.signature", " ".join(record["args"]))
        self.assertNotIn(secret, result.stdout + result.stderr)
        caches = list((self.root / "cache" / "<legacy-tool>-ops").glob("jwt-*"))
        self.assertEqual(len(caches), 1)
        self.assertEqual(caches[0].stat().st_mode & 0o777, 0o600)
        self.assertEqual(caches[0].parent.stat().st_mode & 0o777, 0o700)
        again = self.run_api("call", "read", "ListServers", replies=[{"body": []}])
        self.assertEqual(again.returncode, 0, again.stderr)
        self.assertEqual(len(self.records()), 3)

    def test_cache_scoped_to_endpoint_and_user(self):
        for env in ({}, {"<LEGACY_TOOL>_URL": "http://other:9120"}, {"<LEGACY_TOOL>_USERNAME": "other"}):
            result = self.run_api("servers", replies=[login_reply(), {"body": []}], env=env)
            self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(list((self.root / "cache" / "<legacy-tool>-ops").glob("jwt-*"))), 3)

    def test_http_failure_and_transport_failure_are_not_retried(self):
        for reply in ({"status": 500, "body": {"secret": "do-not-print"}},
                      {"status": 403, "body": {"message": "unauthorized"}},
                      {"status": "000", "exit": 28}):
            with self.subTest(reply=reply):
                # Different user makes every scenario start with a cold cache.
                count = len(self.records())
                result = self.run_api("deploy", "<service>", replies=[login_reply(), reply],
                                      env={"<LEGACY_TOOL>_USERNAME": str(count)})
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout, "")
                self.assertNotIn("do-not-print", result.stderr)
                self.assertEqual(len(self.records()) - count, 2)

    def test_401_refresh_once(self):
        result = self.run_api("servers", replies=[login_reply(), {"status": 401},
                                                  login_reply("new.token.value"), {"body": []}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(self.records()), 4)
        self.assertIn("Bearer new.token.value", self.records()[-1]["config"])

    def test_repeated_401_fails_without_third_login(self):
        result = self.run_api("servers", replies=[login_reply(), {"status": 401},
                                                  login_reply(), {"status": 401}])
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(len(self.records()), 4)
        self.assertEqual(list((self.root / "cache" / "<legacy-tool>-ops").glob("jwt-*")), [])

    def test_response_text_does_not_trigger_auth_retry(self):
        result = self.run_api("clogs", "c", replies=[login_reply(), {"body": {"log": "unauthorized"}}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(self.records()), 2)

    def test_login_failures_and_malformed_json(self):
        scenarios = ([{"status": 403, "body": "password secret"}],
                     [{"body": {"data": {"jwt": "bad\nheader"}}}],
                     [{"body": {}}], [login_reply(), {"body": "not-json"}])
        for index, replies in enumerate(scenarios):
            with self.subTest(index=index):
                result = self.run_api("servers", replies=replies, env={"<LEGACY_TOOL>_USERNAME": str(index)})
                self.assertNotEqual(result.returncode, 0)
                self.assertNotIn("password secret", result.stderr)

    def test_explicit_unreadable_password_file_does_not_fallback(self):
        result = self.run_api("servers", env={"<LEGACY_TOOL>_PASSWORD": "", "<LEGACY_TOOL>_PASSWORD_FILE": "/not-found"})
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.records(), [])
        self.assertFalse(any(r["tool"] == "ssh" for r in self.records("argv")))

    def test_local_password_file(self):
        password = self.root / "password"
        password.write_text("from-file\r\n")
        result = self.run_api("servers", replies=[login_reply(), {"body": []}],
                              env={"<LEGACY_TOOL>_PASSWORD": "", "<LEGACY_TOOL>_PASSWORD_FILE": str(password)})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.records()[0]["body"]["password"], "from-file")

    def test_remote_password_path_is_quoted(self):
        result = self.run_api("servers", replies=[login_reply(), {"body": []}],
                              env={"<LEGACY_TOOL>_PASSWORD": "", "<LEGACY_TOOL>_REMOTE_PASSWORD_FILE": "/tmp/it's a file"})
        self.assertEqual(result.returncode, 0, result.stderr)
        ssh = next(r for r in self.records("argv") if r["tool"] == "ssh")
        import shlex
        self.assertEqual(shlex.split(ssh["args"][-1]), ["cat", "--", "/tmp/it's a file"])
        self.assertIn("/dev/null", ssh["args"])

    def test_check_never_deploys(self):
        result = self.run_api("check", "<service>", replies=[login_reply(),
                              {"expect": "/write/CheckStackForUpdate", "body": {"services": []}}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.records()[-1]["body"], {"stack": "<service>", "skip_auto_update": True})

    def test_body_file_and_deploy_response(self):
        body = self.root / "body.json"
        body.write_text('{"environment":"sensitive-value"}')
        result = self.run_api("call", "write", "UpdateStack", f"@{body}",
                              replies=[login_reply(), {"body": {"ok": True}}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.records()[-1]["body"], {"environment": "sensitive-value"})
        for record in self.records() + self.records("argv"):
            self.assertNotIn("sensitive-value", " ".join(record["args"]))
        result = self.run_api("deploy", "<service>", replies=[
            {"expect": "/execute/DeployStack", "body": {"_id": {"$oid": "abc"}}}])
        self.assertEqual(json.loads(result.stdout), {"_id": {"$oid": "abc"}})

    def test_logs_require_existing_stack_and_supply_services(self):
        result = self.run_api("logs", "missing", replies=[login_reply(), {"body": []}])
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(len(self.records()), 2)
        result = self.run_api("logs", "<service>", "20", replies=[
            {"body": [{"name": "<service>", "info": {"services": [{"service": "web"}]}}]},
            {"expect": "/read/GetStackLog", "body": {"logs": []}}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.records()[-1]["body"], {"stack": "<service>", "services": ["web"], "tail": 20})

    def test_stacks_join_without_exposing_environment(self):
        result = self.run_api("stacks", replies=[login_reply(),
            {"body": [{"name": "<service>", "info": {"state": "running", "services": [
                {"service": "web", "update_available": True}]}}, {"name": "missing", "info": {}}]},
            {"body": [{"name": "<service>", "config": {"auto_pull": True, "environment": "secret-value"}}]}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("UPDATE-AVAILABLE", result.stdout)
        self.assertIn("auto_pull=true", result.stdout)
        self.assertIn("missing", result.stdout)
        self.assertNotIn("secret-value", result.stdout)

    def test_health_is_only_live_summary(self):
        result = self.run_api(replies=[login_reply(), {"body": []}, {"body": []},
                                      {"body": [{"state": "running"}, {"state": "exited"}]}])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("running=1", result.stdout)
        self.assertNotIn("Schedules", result.stdout)


if __name__ == "__main__":
    unittest.main()
