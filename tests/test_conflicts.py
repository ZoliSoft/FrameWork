"""Ownership checks must fail closed for fan-control collisions."""
import unittest

from framework.conflicts import FRAMEWORK_DROPIN, STOCK_UNIT, analyze


class ConflictTests(unittest.TestCase):
    def test_stock_and_framework_override_are_single_owner(self):
        for dropins in ('', FRAMEWORK_DROPIN):
            result = analyze({}, {'FragmentPath': STOCK_UNIT, 'DropInPaths': dropins})
            self.assertTrue(result['fan_safe'])
            self.assertEqual(result['issues'], [])

    def test_unknown_dropin_and_replaced_unit_block_custom_fan(self):
        result = analyze({}, {'FragmentPath': '/etc/systemd/system/custom-fan.service',
                              'DropInPaths': FRAMEWORK_DROPIN + ' /etc/systemd/system/deckard-fan-control.service.d/frame-fan.conf'})
        self.assertFalse(result['fan_safe'])
        self.assertEqual({item['id'] for item in result['issues']}, {'fan_override', 'fan_unit'})

    def test_framey_is_reported_without_claiming_it_controls_the_fan(self):
        result = analyze({('user', 'framey.service'): True},
                         {'FragmentPath': STOCK_UNIT, 'DropInPaths': ''})
        self.assertTrue(result['fan_safe'])
        self.assertEqual(result['issues'][0]['area'], 'dashboard')

    def test_unavailable_fan_owner_blocks_custom_profile(self):
        self.assertFalse(analyze({}, {})['fan_safe'])
