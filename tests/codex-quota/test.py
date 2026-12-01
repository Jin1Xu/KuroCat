#!/usr/bin/env python3
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def fake_server():
    def send(message):
        print(json.dumps(message), flush=True)

    def bucket(duration, used):
        return {"windowDurationMins": duration, "usedPercent": used}

    init = json.loads(input())
    assert init["method"] == "initialize"
    send({"id": init["id"], "result": {}})
    assert json.loads(input())["method"] == "initialized"
    read = json.loads(input())
    assert read["method"] == "account/rateLimits/read"
    first = {"primary": bucket(300, 50), "secondary": bucket(10080, 100)}
    first["primary"]["resetsAt"] = 1800000000
    first["secondary"]["resetsAt"] = 1800086400
    send({"id": read["id"], "result": {"rateLimitsByLimitId": {"codex": first}}})
    time.sleep(0.35)
    for name in ["other", "codex"]:
        window = {"limitId": name, "primary": bucket(10080, 100 if name == "other" else 0)}
        send({"method": "account/rateLimits/updated", "params": {"rateLimits": window}})
        time.sleep(0.35)


def run():
    source = Path(__file__).resolve()
    repo = source.parents[2]
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "codex").symlink_to(source)
        binary = root / "monitor"
        subprocess.run(["c++", "-std=c++17", "-pthread", str(repo / "shared/CodexQuota.cpp"),
                        str(source.with_name("monitor_test.cpp")), "-o", str(binary)], check=True)
        env = {**os.environ, "HOME": directory, "PATH": directory + os.pathsep + os.environ["PATH"], "TZ": "UTC"}
        expected = ["Codex … #97a3ab", "Codex · 5h 50% #3b82f6 / 7d 0% #ef4444",
                    "Codex · 7d 100% #22c55e", "Codex — #97a3ab"]
        for args in ([], [root / "missing"]):
            result = subprocess.check_output([binary, *args], env=env, text=True, timeout=10).splitlines()
            assert result == expected, result

        desktop_cli = root / "desktop codex"
        (root / "codex").rename(desktop_cli)
        (root / "codex").symlink_to("/usr/bin/false")
        result = subprocess.check_output([binary, desktop_cli], env=env, text=True, timeout=10).splitlines()
        assert result == expected, result
        print("Codex quota: executable selection, initial read, live update and disconnect passed")


if __name__ == "__main__":
    if sys.argv[1:] == ["app-server"]:
        fake_server()
    else:
        run()
