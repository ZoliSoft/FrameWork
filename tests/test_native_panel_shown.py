"""A panel open beside its window but not drawn says why and is drawn again (2026-11-22: open, its
window there, nothing on screen until the Command Bar was grabbed)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native_source import overlay_source  # noqa: E402

SOURCE = overlay_source()


def copy_frame():
    start = SOURCE.index('auto copyFrame = [&](bool immediate) {')
    return SOURCE[start:SOURCE.index('\n  };\n', start)]


class NativePanelShownTest(unittest.TestCase):
    def test_every_early_return_while_unshown_names_its_reason(self):
        body = copy_frame()
        for reason in ("waiting for the page's layout", "the page's picture was", "the page is not painted",
                       "its texture upload failed", "SteamVR did not show it"):
            self.assertIn(reason, body)
        self.assertEqual(body.count('blocked("its texture upload failed")'), 2)

    def test_a_panel_left_unshown_is_reported_once_and_drawn_again(self):
        body = copy_frame()
        watch = body[:body.index('if (!open || !loaded) return;')]
        self.assertIn('if (open && !stowed && !shown) {', watch)
        self.assertIn('sinceUnshown.elapsed() > 1500', watch)
        self.assertIn('if (!unshownReported) {', watch)
        self.assertIn('previousImageHash.clear(); awaitLayout = false;', watch)
        self.assertIn('FrameWorkUI.ensureOpen()', watch)
        # Shown, closed or put away: the watch starts over.
        self.assertIn('sinceUnshown.invalidate(); unshownReported = false;', watch)


if __name__ == '__main__':
    unittest.main()
