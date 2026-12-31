"""The tests of the evaluation suite (T88) with a model that answers with recorded texts (fakeclaude.py).

    python3 evalstests.py <build folder>"""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
RUN = HERE.parent.parent / "evals" / "run.py"
BUILD = None


def evaluate(*arguments, answers="answers"):
    environment = dict(os.environ, IKIZAMA_FAKE_ANSWERS=str(HERE / answers), PYTHONIOENCODING="utf-8")
    return subprocess.run([sys.executable, str(RUN), "--build-dir", BUILD, "--claude", str(HERE / "fakeclaude.py"),
                           *arguments], capture_output=True, text=True, encoding="utf-8", env=environment)


class EvaluationTests(unittest.TestCase):
    TASKS = ["fizzbuzz", "palindrome", "read-values", "roman", "topwords"]

    def report(self, *arguments):
        """The JSON report and the text of a run."""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "report.json"
            result = evaluate("--model", "fake", "--json", str(path), *arguments)
            self.assertEqual(result.returncode, 0, result.stderr)
            return json.loads(path.read_text(encoding="utf-8")), result.stdout

    def test_the_judgement(self):
        report, text = self.report(*self.TASKS)
        tasks = report["tasks"]
        self.assertEqual([name for name in self.TASKS if tasks[name]["solved"]], ["fizzbuzz", "read-values", "topwords"])
        # Right at once; wrong for the tests; right after the errors; never compiled.
        self.assertEqual((tasks["fizzbuzz"]["rounds"], tasks["fizzbuzz"]["passed"]), (1, 2))
        self.assertEqual((tasks["palindrome"]["rounds"], tasks["palindrome"]["passed"]), (1, 1))
        self.assertIn("isPalindrome", tasks["palindrome"]["failure"])
        self.assertEqual((tasks["topwords"]["rounds"], tasks["topwords"]["codes"]), (2, ["E0100"]))
        self.assertNotIn("rounds", tasks["roman"])
        self.assertEqual(tasks["roman"]["codes"], ["E0200"] * 3)
        self.assertEqual(tasks["roman"]["output_tokens"], 300)
        self.assertEqual(tasks["roman"]["model"], "fake-1")
        summary = report["summary"]
        self.assertEqual((summary["solved"], summary["first_try"], summary["compiled"]), (3, 2, 3))
        self.assertIn("solved 3 of 5; programs that compile at the first try 2 of 4, in the end 3", text)
        self.assertIn("errors met: E0200 3, E0100 1", text)

    def test_the_tools(self):
        report, text = self.report("--mcp", "fizzbuzz")
        self.assertEqual(report["key"], "fake+mcp")
        self.assertEqual(report["tasks"]["fizzbuzz"]["tool_calls"], {"check": 1})
        self.assertEqual(report["tasks"]["fizzbuzz"]["tool_codes"], ["E0200"])
        self.assertIn("tools called: check 1", text)

    def test_the_comparison(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "before.json"
            before = {"fake": {"tasks": {"fizzbuzz": {"kind": "write", "solved": False},
                                         "palindrome": {"kind": "write", "solved": True, "rounds": 1}}}}
            path.write_text(json.dumps(before), encoding="utf-8")
            _, text = self.report("--reference", str(path), "fizzbuzz", "palindrome")
            self.assertIn("before: solved 1 of the same 2, at the first try 1; now solved: fizzbuzz; "
                          "not solved any more: palindrome", text)

    def test_the_saved_results(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "results.json"
            self.report("--save", str(path), "--", "palindrome")
            self.report("--save", str(path), "--", "fizzbuzz")
            saved = json.loads(path.read_text(encoding="utf-8"))["fake"]
            self.assertEqual(list(saved["tasks"]), ["fizzbuzz", "palindrome"])
            self.assertEqual((saved["summary"]["tasks"], saved["summary"]["solved"]), (2, 1))
            self.assertNotIn("failure", saved["tasks"]["palindrome"])

    def test_no_answer(self):
        result = evaluate("--model", "fake", "stack")
        self.assertEqual(result.returncode, 1)
        self.assertIn("error: stack: Claude Code: !the limit was reached", result.stderr)

    def test_wrong_arguments(self):
        self.assertIn("unknown task nothing", evaluate("--model", "fake", "nothing").stderr)
        self.assertIn("--model is needed", evaluate("fizzbuzz").stderr)


if __name__ == "__main__":
    BUILD = sys.argv.pop(1)
    unittest.main()
