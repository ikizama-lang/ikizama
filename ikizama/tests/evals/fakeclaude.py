"""Claude Code for the tests of the evaluation suite (T88): it answers with the files of a folder.

IKIZAMA_FAKE_ANSWERS is a folder with `<task>.<round>.md`; the task is found by the text of the prompt, the round by the
errors that the prompt gives back. An answer that starts with `!` is an error of the service."""

import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "evals"))

import run  # noqa: E402


def option(name):
    return sys.argv[sys.argv.index(name) + 1]


def main():
    prompt = sys.stdin.buffer.read().decode("utf-8").replace("\r\n", "\n")
    assert "-p" in sys.argv and option("--tools") == "", "a model without built-in tools"
    assert "# Ikizama for AI assistants" in Path(option("--system-prompt-file")).read_text(encoding="utf-8")
    assert not os.listdir("."), "an empty folder"
    task = next(task for task in run.load_tasks([]) if prompt.startswith(task.prompt("--mcp-config" in sys.argv)))
    second = "It does not compile:" in prompt
    path = Path(os.environ["IKIZAMA_FAKE_ANSWERS"]) / f"{task.name}.{2 if second else 1}.md"
    text = path.read_text(encoding="utf-8")
    events = []

    if "--mcp-config" in sys.argv:
        servers = json.loads(Path(option("--mcp-config")).read_text(encoding="utf-8"))["mcpServers"]
        assert Path(servers["ikizama"]["command"]).is_file()
        call = {"type": "tool_use", "id": "1", "name": "mcp__ikizama__check", "input": {"code": "x"}}
        answer = {"type": "tool_result", "tool_use_id": "1", "content": [{"type": "text", "text": "error[E0200]: x"}]}
        events += [{"type": "assistant", "message": {"content": [call]}},
                   {"type": "user", "message": {"content": [answer]}}]

    events.append({"type": "result", "is_error": text.startswith("!"), "result": text.strip(),
                   "usage": {"output_tokens": 100}, "total_cost_usd": 0.001, "modelUsage": {"fake-1": {}}})

    for event in events:
        print(json.dumps(event))


if __name__ == "__main__":
    main()
