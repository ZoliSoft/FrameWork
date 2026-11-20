import asyncio
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import AsyncMock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'pc'))
import screensctl
import stream_budget


class MonitorBudgetTests(unittest.TestCase):
    def test_multilink_uses_driver_measurement_without_adding_paths(self):
        links = stream_budget.clean_links({'links': [
            {'name': 'Wireless Adapter', 'connected': True, 'quality': 'Excellent', 'packet_loss_percent': 0, 'ping_ms': 4},
            {'name': 'Wi-Fi Connection', 'connected': True, 'quality': 'Good', 'packet_loss_percent': 0, 'ping_ms': 7}]})
        single = stream_budget.describe(200, links[:1], 100, now=101)
        multi = stream_budget.describe(200, links, 100, now=101)
        self.assertEqual(single['usable_mbps'], 160)
        self.assertEqual(multi['usable_mbps'], 160)
        self.assertEqual(multi['active_links'], 2)
        self.assertFalse(stream_budget.describe(200, links, 100, now=116)['measured'])
        self.assertFalse(stream_budget.describe(float('nan'), links, 100, now=101)['measured'])
        links[0].update(quality='Poor', packet_loss_percent=8, ping_ms=90)
        self.assertFalse(stream_budget.describe(200, links, 100, now=101)['degraded'])
        self.assertTrue(stream_budget.describe(200, links[:1], 100, now=101)['degraded'])

    def test_invalid_transport_samples_are_rejected(self):
        for value in ({}, {'links': [] , 'capacity': 1000}, {'links': [{'name': 'Wi-Fi', 'connected': 1}]},
                      {'links': [{'name': 'Wi-Fi', 'connected': True, 'ping_ms': float('nan')}]},
                      {'links': [{'name': 'Wi-Fi', 'connected': True, 'packet_loss_percent': True}]}):
            with self.subTest(value=value), self.assertRaises(ValueError):
                stream_budget.clean_links(value)

    def test_capacity_comes_from_existing_settings_page_only(self):
        socket = type('Socket', (), {})()
        socket.send = AsyncMock()
        socket.recv = AsyncMock(return_value={'id': 1, 'result': {'result': {'value': 250}}})
        socket.close = AsyncMock()
        with patch.object(stream_budget.cdp, 'pages', AsyncMock(return_value=[{'webSocketDebuggerUrl': 'ws://127.0.0.1:8087/test'}])), \
                patch.object(stream_budget.cdp.WebSocket, 'connect_discovered', AsyncMock(return_value=socket)) as connect:
            self.assertEqual(asyncio.run(stream_budget.read_capacity()), 250)
            self.assertEqual(connect.call_args.kwargs['port'], 8087)
            self.assertIn('network_tested_bandwidth', socket.send.call_args.args[0]['params']['expression'])
            socket.close.assert_awaited_once()

    def test_independent_120fps_persistence_and_primary_selection(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(screensctl, 'state_dir', return_value=Path(tmp)):
            screensctl.atomic_json(Path(tmp) / 'screens.json', {**screensctl.DEFAULTS, 'enabled': True, 'screens': [
                {'id': 'monitor-0', 'source_id': 'DP-3'}, {'id': 'monitor-1', 'source_id': 'Virtual-1'}]})
            live = {'connected': True, 'features': {'per_monitor_controls': True, 'per_monitor_fps': True, 'monitor_budget': True}}
            with patch.object(screensctl, 'status', return_value=live):
                a = screensctl.configure('set', screen='monitor-0', settings={'fps': 120})
                self.assertEqual(a['fps'], 30)
                self.assertEqual(a['screens'][0]['fps'], 120)
                self.assertNotIn('fps', a['screens'][1])
                b = screensctl.configure('set', screen='monitor-1', settings={'fps': 15})
                self.assertEqual(b['screens'][0]['fps'], 120)
                self.assertEqual(b['screens'][1]['fps'], 15)
                self.assertEqual(screensctl.configure('primary', screen='monitor-1')['primary_screen'], 'monitor-1')
                self.assertEqual(screensctl.configure('set', screen='monitor-0', settings={'fps': 0})['screens'][0]['fps'], 0)
                before = (Path(tmp) / 'screens.json').read_bytes()
                with self.assertRaises(ValueError):screensctl.configure('set', screen='monitor-0', settings={'fps': 145})
                self.assertEqual((Path(tmp) / 'screens.json').read_bytes(), before)

    @unittest.skipUnless(shutil.which('g++'), 'requires g++')
    def test_geometry_and_priority_budget(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'layout'
            subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror',
                            str(ROOT / 'tests/bracer_layout_test.cpp'), '-o', str(binary)], check=True, capture_output=True)
            result = subprocess.run([str(binary)], check=True, capture_output=True, text=True)
            self.assertIn('passed', result.stdout)

    @unittest.skipUnless(shutil.which('g++') and Path('/tmp/framework-openvr-sdk/openvr.h').is_file(), 'requires OpenVR headers')
    def test_stream_ceiling_readback_and_preference_restoration(self):
        source = r'''
#include "screens_network_budget.hpp"
#include <cassert>
struct Settings {
 bool automatic=true,ignoreMode=false,ignoreLimit=false,fail=false;float limit=230;
 bool GetBool(const char*,const char*,vr::EVRSettingsError *e){*e=fail?vr::VRSettingsError_ReadFailed:vr::VRSettingsError_None;return automatic;}
 float GetFloat(const char*,const char*,vr::EVRSettingsError *e){*e=fail?vr::VRSettingsError_ReadFailed:vr::VRSettingsError_None;return limit;}
 void SetBool(const char*,const char*,bool v,vr::EVRSettingsError *e){*e=vr::VRSettingsError_None;if(!ignoreMode)automatic=v;}
 void SetFloat(const char*,const char*,float v,vr::EVRSettingsError *e){*e=vr::VRSettingsError_None;if(!ignoreLimit)limit=v;}
};
int main(){
 Settings s;ScreensNetworkBudget guard;
 assert(guard.apply(&s,160,true) && !s.automatic && s.limit==160);
 assert(guard.apply(&s,120,true) && s.limit==120);
 guard.restore(&s);assert(s.automatic && s.limit==230);
 s.automatic=false;s.limit=230;assert(guard.automatic(&s,true) && s.automatic);guard.restore(&s);assert(!s.automatic && s.limit==230);
 s.automatic=false;s.limit=100;assert(guard.apply(&s,160,true) && s.limit==100);guard.restore(&s);assert(!s.automatic && s.limit==100);
 s.automatic=true;s.limit=230;s.ignoreMode=true;assert(!guard.apply(&s,160,true));s.ignoreMode=false;
 s.ignoreLimit=true;assert(!guard.apply(&s,120,true));s.ignoreLimit=false;
 s.fail=true;assert(!guard.apply(&s,100,true));s.fail=false;
 assert(guard.apply(&s,100,true));s.limit=75;guard.restore(&s);assert(s.limit==75);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            cpp = Path(tmp) / 'test.cpp';cpp.write_text(source)
            binary = Path(tmp) / 'test'
            subprocess.run(['g++', '-std=c++17', '-O2', '-I/tmp/framework-openvr-sdk', '-I'+str(ROOT/'pc/native'), str(cpp), '-o', str(binary)], check=True, capture_output=True)
            subprocess.run([str(binary)], check=True)


if __name__ == '__main__':unittest.main()
