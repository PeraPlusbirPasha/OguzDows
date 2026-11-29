import subprocess
import sys
import unittest

from support import ROOT, load

ci = load("oguzdows_ci_run", "scripts/ci-run.py")


class CIRunTests(unittest.TestCase):
    def command(self, *args):
        return subprocess.run([sys.executable, str(ROOT / "scripts/ci-run.py"), *args],
                              capture_output=True, text=True, check=False)

    def test_success_keeps_output_and_emits_no_failure_annotation(self):
        result = self.command("--", sys.executable, "-c", "print('tamam')")
        self.assertEqual(result.returncode, 0)
        self.assertEqual(result.stdout, "tamam\n")

    def test_failure_preserves_exit_code_and_reports_stderr(self):
        result = self.command("--title", "GTK, kontrolü", "--", sys.executable, "-c",
                              "import sys; print('asıl hata %', file=sys.stderr); sys.exit(7)")
        self.assertEqual(result.returncode, 7)
        self.assertIn("asıl hata %\n", result.stdout)
        self.assertIn("::error title=GTK%2C kontrolü::asıl hata %25%0A", result.stdout)

    def test_missing_program_is_reported_without_a_traceback(self):
        result = self.command("--", "/nonexistent/oguzdows-ci-command")
        self.assertEqual(result.returncode, 127)
        self.assertIn("::error", result.stdout)
        self.assertNotIn("Traceback", result.stderr)

    def test_an_empty_command_is_rejected(self):
        self.assertEqual(self.command("--").returncode, 2)

    def test_long_failure_keeps_the_actual_end_inside_annotations_api_limit(self):
        result = self.command('--', sys.executable, '-c',
                              "import sys; print('progress' * 2000); print('ACTUAL-LAST-ERROR'); sys.exit(1)")
        annotation = result.stdout.split('::error ', 1)[1]
        self.assertIn('ACTUAL-LAST-ERROR', annotation)
        self.assertLess(len(annotation), 4096)

    def test_mask_commands_are_passed_once_but_never_reescaped_into_failure_notices(self):
        # Synthetic capability only. A percent-encoded URL would no longer match
        # the runner's secret mask after escape_data changes % into %25.
        secret = 'https://example.invalid/file?sig=SYNTHETIC%2Fsecret&jwt=TEST-ONLY'
        for prefix in ('', 'progress '):
            with self.subTest(prefix=prefix):
                result = self.command('--', sys.executable, '-c',
                                      'import sys; print(' + repr(prefix + '::add-mask::' + secret)
                                      + "); print('ACTUAL-ERROR'); sys.exit(1)")
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout.count(secret), 1)
                annotation = result.stdout.split('::error ', 1)[1]
                self.assertNotIn('SYNTHETIC', annotation)
                self.assertNotIn('::add-mask::', annotation)
                self.assertIn('ACTUAL-ERROR', annotation)
                self.assertIn('[secret mask registered]', annotation)

    def test_workflow_command_escaping(self):
        self.assertEqual(ci.escape_data("%\r\n::x"), "%25%0D%0A::x")


if __name__ == "__main__":
    unittest.main()
