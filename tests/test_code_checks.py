"""tools/check_code.py: the repository is clean, and the checks find what they are for."""
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_code  # noqa: E402


class CodeCheckTests(unittest.TestCase):
    def test_repository_has_no_undefined_names_unused_imports_or_unparsable_scripts(self):
        result = subprocess.run([sys.executable, str(ROOT / 'tools/check_code.py')], capture_output=True, text=True,
                                check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_undefined_names_are_found_in_every_function_and_lambda(self):
        source = '''import os
TOP = 1
try:
    import json
except ImportError:
    json = None
def outer():
    global LATER
    LATER = 2
    return [lambda: missing_in_lambda + TOP + LATER + len(os.sep) + json.dumps(1)]
class Thing:
    def method(self):
        return missing_in_method, __file__
'''
        self.assertEqual(set(check_code.undefined_names('x.py', source)), {'missing_in_lambda', 'missing_in_method'})

    def test_unused_imports_unless_kept_on_purpose(self):
        source = '''import os
import sys  # noqa: E402,F401
import json  # noqa: E402
from pathlib import (Path,
                     PurePath)  # noqa: F401
import re
re.compile('x')
'''
        self.assertEqual(set(check_code.unused_imports('x.py', source)), {'os', 'json'})


if __name__ == '__main__':
    unittest.main()
