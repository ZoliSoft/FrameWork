#!/usr/bin/env python3
"""Local FrameWork troubleshooting, control, and install readiness commands."""
import argparse
import asyncio
import json
import os
import platform
import select
import subprocess
import sys
from pathlib import Path

from framework import __version__
from framework.cdp import WebSocket, overlay_key, overlay_pages, pages
from framework.config import Store
from framework.fan_probe import sample as fan_sample
from framework.desktop_rpc import call as control_call, serve_stdio
from framework.desktop_utilities import MAX_CLIPBOARD, diagnostic_archive, list_files, DEFAULT_TRANSFER_FOLDER

TARGETS = {
    'main': 'valve.steam.gamepadui.main',
    'bar': 'valve.steam.gamepadui.bar',
}


def debugger_exposures():
    """Return debugger listeners reachable beyond loopback, or fail if unknown."""
    result = subprocess.run(['ss', '-ltnH'], text=True, capture_output=True,
                            timeout=3, check=True)
    exposed = []
    for line in result.stdout.splitlines():
        fields = line.split()
        if len(fields) < 4:
            continue
        local = fields[3]
        if any(local.endswith(':' + port) for port in ('8080', '8081', '8087', '8088')):
            if not (local.startswith('127.') or local.startswith('[::1]:') or local.startswith('::1:')):
                exposed.append(local)
    return exposed


# SteamOS's own forwards of Steam's and SteamVR's debugger ports to the network: Steam's Developer
# Mode turns them on (steamos-devkit-mode), again after a SteamOS update clears its record of it.
PORT_FORWARDS = {'8081': 'steam-web-debug-portforward.service', '8088': 'steamvr-web-debug-portforward.service'}


class DebuggerForwardsActive(RuntimeError):
    """The PC installer can close the active SteamOS forwarding services with sudo."""


def audit_debugger():
    try:
        return debugger_exposures()
    except (OSError, subprocess.SubprocessError) as error:
        raise RuntimeError('Could not audit debugger listeners with ss -ltnH') from error


def active_forward_units(exposed):
    matched = {PORT_FORWARDS.get(address.rsplit(':', 1)[-1]) for address in exposed}
    if None in matched:
        return []
    units = sorted(matched)
    for unit in units:
        result = subprocess.run(['systemctl', 'show', '-p', 'ActiveState', '-p', 'FragmentPath', unit],
                                text=True, capture_output=True, timeout=3, check=False)
        properties = dict(line.split('=', 1) for line in result.stdout.splitlines() if '=' in line)
        fragment = Path(properties.get('FragmentPath', ''))
        if (result.returncode or properties.get('ActiveState') != 'active' or
                fragment.resolve() != Path('/usr/lib/systemd/system', unit).resolve()):
            return []
    return units


def close_debugger_forwards():
    exposed = audit_debugger()
    if not exposed:
        return
    units = active_forward_units(exposed)
    if not units:
        raise RuntimeError(exposure_message(exposed))
    password = sys.stdin.readline().removesuffix('\n')
    if not password:
        raise RuntimeError('Enter the Frame password to close the SteamOS debugger forwards.')
    result = subprocess.run(['sudo', '-S', '-k', '-p', '', '--', '/usr/bin/systemctl', 'disable', '--now', *units],
                            input=password + '\n', text=True, capture_output=True, timeout=25, check=False)
    if result.returncode:
        raise RuntimeError('Could not close the SteamOS debugger forwards. Check the Frame password and sudo access.')
    exposed = audit_debugger()
    if exposed:
        raise RuntimeError(exposure_message(exposed))
    print('SteamOS debugger forwarding is disabled.')


def exposure_message(exposed, units=()):
    """Why the install stops for `exposed` listeners, and, for SteamOS's forwards, how to end them."""
    message = ('Debugger listener exposed beyond loopback: ' + ', '.join(exposed) + '. Anyone on the network '
               'could control Steam through it, so FrameWork will not install.')
    if units:
        message += (' These are SteamOS\'s debugger port forwards, which Steam\'s Developer Mode turns on (again after '
                    'a SteamOS update). Turn them off on the Frame (SSH and Developer Mode stay on): '
                    'sudo systemctl disable --now ' + ' '.join(units))
    return message


def target_pages(tabs):
    found = {}
    for name, overlay in TARGETS.items():
        matches = overlay_pages(tabs, overlay)
        if len(matches) != 1:
            keys = sorted({key for tab in tabs if (key := overlay_key(tab)) is not None})
            raise RuntimeError(f'Expected one Steam {name} page; found {len(matches)}. '
                               f'Available overlay keys: {keys[:20]}')
        found[name] = matches[0]
    return found


async def evaluate(tab, expression):
    ws = await WebSocket.connect_discovered(tab['webSocketDebuggerUrl'])
    try:
        await ws.send({'id': 1, 'method': 'Runtime.evaluate',
                       'params': {'expression': expression, 'returnByValue': True}})
        while True:
            data = await asyncio.wait_for(ws.recv(), timeout=5)
            if data is None:
                raise RuntimeError('CDP connection closed')
            if data.get('id') == 1:
                if data.get('error') or (data.get('result') or {}).get('exceptionDetails'):
                    raise RuntimeError('Steam UI evaluation failed')
                return (data.get('result') or {}).get('result', {}).get('value')
    finally:
        await ws.close()


async def preflight():
    print('FrameWork read-only preflight')
    print('Machine:', platform.machine(), '| Python:', platform.python_version())
    exposed = audit_debugger()
    if exposed:
        units = active_forward_units(exposed)
        if units:
            raise DebuggerForwardsActive(exposure_message(exposed, units))
        raise RuntimeError(exposure_message(exposed))
    print('Debugger listeners: no non-loopback exposure detected')
    found = target_pages(await pages(8080))
    for name, tab in found.items():
        expression = ('''(() => {
          let p=document.querySelector('img.avatar');
          while(p && p.getBoundingClientRect().width < 200) p=p.parentElement;
          return Boolean(p && p!==document.body && p.isConnected && p.children.length>=2);
        })()''' if name == 'bar' else 'Boolean(document.body)')
        if await evaluate(tab, expression) is not True:
            raise RuntimeError(f'Steam {name} page lacks the expected DOM landmark; run snapshot')
        print(f'Steam {name} page: reachable; expected DOM landmark present')
    # Framey is reported by the conflict scan below only when it is actually running.
    for service in ('framework.service',):
        try:
            result = subprocess.run(['systemctl', '--user', 'is-active', service],
                                    text=True, capture_output=True, timeout=3, check=False)
            print(service + ':', result.stdout.strip() or 'inactive/unavailable')
        except (OSError, subprocess.TimeoutExpired):
            print(service + ': unable to query user service')
    from framework.conflicts import scan as scan_conflicts
    conflicts = scan_conflicts()
    for issue in conflicts['issues']:
        print('Conflict:', issue['detail'])
    if conflicts['issues']:
        raise RuntimeError('Resolve FrameWork ownership conflicts before installing')
    print('Conflicting services and fan overrides: none detected')
    print('Preflight passed; no files or services were changed.')


def _running(binary):
    """Whether a process is running `binary` (only this user's processes can be read)."""
    target = str(binary.resolve())
    for pid in filter(str.isdigit, os.listdir('/proc')):
        try:
            if os.readlink(f'/proc/{pid}/exe') == target:
                return True
        except OSError:
            continue
    return False


async def diagnose():
    print(f'FrameWork v{__version__} diagnostics')
    print('Machine:', platform.machine(), '| Python:', platform.python_version())
    config = Store()
    folders = config.state['modules']['dock_folders']['folders']
    print('Layout:', str(config.path), '| exists:', config.path.exists(), '| recovery:', config.recovered)
    print('Folders:', len(folders), '| assigned icons:',
          len(config.state['modules']['dock_folders'].get('root_members', [])) +
          sum(len(f['members']) for f in folders))
    native = Path(__file__).resolve().parent / 'native' / 'frame_overlay'
    if native.is_file() and os.access(native, os.X_OK):
        # The service keeps the helper running (closed) while SteamVR runs.
        running = _running(native)
        print('Native OpenVR panel renderer: installed,',
              'running (kept warm while SteamVR runs)' if running else 'not running (starts with SteamVR)')
    else:
        print('Native OpenVR panel renderer: dashboard fallback active')
    controls_helper = native.with_name('framework_input')
    controls_conf = config.state['modules'].get('controls', {})
    if not controls_helper.is_file():
        print('Controls helper: not built (needs the native OpenVR build)')
    elif not controls_conf.get('enabled'):
        print('Controls (aux button, knocks, taps): off')
    else:
        print('Controls (aux button, knocks, taps): on,',
              'running' if _running(controls_helper) else 'not running (starts with SteamVR)')
    found = target_pages(await pages(8080))
    for name, tab in found.items():
        expression = ("Boolean(window.FrameWorkUI && document.getElementById('framework-main'))"
                      if name == 'main' else
                      "Boolean(window.FrameWorkBar && document.querySelector('.fw-bar-button'))")
        if await evaluate(tab, expression) is not True:
            raise RuntimeError(f'Steam {name} injection is not ready; inspect framework.service logs')
        print(f'Steam {name} injection: ready')
    # Framey is reported by the conflict scan below only when it is actually running.
    for service in ('framework.service',):
        try:
            p = subprocess.run(['systemctl', '--user', 'is-active', service],
                               text=True, capture_output=True, timeout=3, check=False)
            print(service + ':', p.stdout.strip() or 'unavailable')
        except (OSError, subprocess.TimeoutExpired):
            print(service + ': unable to query user service')
    from framework.conflicts import scan as scan_conflicts
    conflicts = scan_conflicts()
    for issue in conflicts['issues']:
        print('Conflict:', issue['detail'])
    if conflicts['issues']:
        raise RuntimeError('FrameWork ownership conflict detected')
    print('Conflicting services and fan overrides: none detected')
    print('No debug ports or services were changed by this diagnostic.')


def fan_probe():
    """First Cooling test: observe the stock service and sensors without fan writes."""
    result = subprocess.run(['systemctl', 'is-active', 'deckard-fan-control.service'],
                            text=True, capture_output=True, timeout=3, check=False)
    state = result.stdout.strip() or 'unknown'
    data = fan_sample()
    data['controller_service'] = state
    data['frame_fan_override'] = Path(
        '/etc/systemd/system/deckard-fan-control.service.d/frame-fan.conf').exists()
    print(json.dumps(data, indent=2, sort_keys=True))
    print('Read-only probe; no fan settings were changed.')
    if state != 'active' or data['fan_device_count'] != 1 or data['rpm_raw'] is None:
        raise RuntimeError('Cooling baseline failed: stock service or fan reading unavailable')
    if data['frame_fan_override']:
        raise RuntimeError('Cooling baseline failed: Frame Fan still owns the controller override')


def desktop_utility(kind):
    if kind == 'list-files':
        config = Store().state['modules']['customization']
        print(json.dumps(list_files(config.get('transfer_folder', DEFAULT_TRANSFER_FOLDER)), ensure_ascii=False))
        return
    if kind == 'diagnostics':
        sys.stdout.buffer.write(diagnostic_archive())
        return
    helper = Path(__file__).resolve().parent / 'native/framework_clipboard'
    if not helper.is_file() or not os.access(helper, os.X_OK):
        raise RuntimeError('Frame clipboard helper is not installed')
    env = dict(os.environ)
    env.setdefault('DISPLAY', ':0')
    if kind == 'clipboard-get':
        result = subprocess.run([str(helper), 'get'], capture_output=True, timeout=8, env=env, check=True)
        if len(result.stdout) > MAX_CLIPBOARD:
            raise ValueError('Clipboard text is too large')
        sys.stdout.buffer.write(result.stdout)
        return
    if kind == 'clipboard-set':
        data = sys.stdin.buffer.read(MAX_CLIPBOARD + 1)
        if len(data) > MAX_CLIPBOARD:
            raise ValueError('Clipboard text is too large')
        process = subprocess.Popen([str(helper), 'set'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   stderr=subprocess.DEVNULL, env=env, start_new_session=True)
        process.stdin.write(data)
        process.stdin.close()
        if not select.select([process.stdout], [], [], 8)[0] or process.stdout.readline().strip() != b'ready':
            process.kill()
            raise RuntimeError('Frame clipboard did not accept the text')
        process.stdout.close()
        print('Clipboard sent to Frame')
        return
    raise ValueError('Unknown desktop utility')


async def snapshot(out):
    tabs = await pages(8080)
    matches = overlay_pages(tabs, TARGETS['bar'])
    if len(matches) != 1:
        raise RuntimeError(f'Expected one Steam bar page for snapshot; found {len(matches)}')
    # Capture only visible structure, labels and geometry. Never include source
    # URLs, page HTML, input values, cookies, or JavaScript state.
    expression = r'''(() => {
      const rect = e => { const r=e.getBoundingClientRect();
        return [r.x,r.y,r.width,r.height].map(n=>Math.round(n)); };
      const imagePath = e => { const s=e.tagName==='IMG'?(e.getAttribute('src')||''):'';
        if(!s || /^(data:|blob:)/i.test(s)) return '';
        try { return new URL(s,location.href).pathname.slice(0,240); }
        catch (_) { return ''; } };
      const overlayImageQuery = e => {
        const s=e.tagName==='IMG'?(e.getAttribute('src')||''):'';
        if(!s || /^(data:|blob:)/i.test(s)) return [];
        try { const u=new URL(s,location.href);
          if(u.pathname!=='/overlays/thumbnail') return [];
          return Array.from(u.searchParams).slice(0,12).map(([name,value])=>({
            name:name.slice(0,60),
            value:value.length<=180 &&
              ((/^(overlaykey|overlay_key)$/i.test(name) && /^[a-z0-9_.:-]+$/i.test(value)) ||
               (/^key$/i.test(name) && /^(valve\.|steam\.)[a-z0-9_.:-]+$/i.test(value)))?
              value:'<redacted>',
            length:value.length}));
        } catch (_) { return []; }
      };
      const brief = e => ({tag:e.tagName,
        className:typeof e.className==='string'?e.className.slice(0,140):'',
        role:String(e.getAttribute('role')||'').slice(0,50),
        aria:String(e.getAttribute('aria-label')||'').slice(0,100),
        title:String(e.getAttribute('title')||'').slice(0,100),
        alt:String(e.getAttribute('alt')||'').slice(0,100),
        imagePath:imagePath(e),
        overlayImageQuery:overlayImageQuery(e),
        dataKeys:Array.from(e.attributes).filter(a=>a.name.startsWith('data-'))
          .map(a=>a.name).slice(0,12),
        text:e.children.length<3?String(e.textContent||'').trim().slice(0,80):'',
        rect:rect(e),children:e.children.length});
      const avatar=document.querySelector('img.avatar');
      const ancestors=[];
      for(let e=avatar,i=0;e && i<8;e=e.parentElement,i++)
        ancestors.push({node:brief(e),siblings:Array.from(e.parentElement?.children||[])
          .slice(0,30).map(brief)});
      const controls=Array.from(document.querySelectorAll(
        'button,a,[role="button"],[aria-label],[title],img,svg,[style*="background-image"]'))
        .filter(e=>{const r=e.getBoundingClientRect();return r.width>5&&r.height>5;})
        .slice(0,350).map(e=>({node:brief(e),
          parents:[e.parentElement,e.parentElement?.parentElement,e.parentElement?.parentElement?.parentElement]
            .filter(Boolean).map(brief)}));
      return {viewport:[innerWidth,innerHeight],visibility:document.visibilityState,
        showDashboardApi:typeof window.SteamClient?.OpenVR?.VROverlay?.ShowDashboard,
        avatarAncestors:ancestors,controls};
    })()'''
    result = {'bar': await evaluate(matches[0], expression),
              'overlayKeys': sorted({key for tab in tabs if (key := overlay_key(tab))})}
    main = overlay_pages(tabs, TARGETS['main'])
    if len(main) == 1:
        result['main'] = await evaluate(main[0], '''(() => {
          const p=document.getElementById('framework-main');
          const r=p?.getBoundingClientRect();
          return {viewport:[innerWidth,innerHeight],visibility:document.visibilityState,
            panelDisplay:p?.style.display||'',panelRect:r?[r.x,r.y,r.width,r.height].map(Math.round):null,
            showDashboardApi:typeof window.SteamClient?.OpenVR?.VROverlay?.ShowDashboard};
        })()''')
    shared = [tab for tab in tabs if tab.get('type') == 'page'
              and tab.get('title') == 'SharedJSContext'
              and tab.get('webSocketDebuggerUrl')]
    result['sharedContextCount'] = len(shared)
    if len(shared) == 1:
        result['sharedShowDashboardApi'] = await evaluate(
            shared[0], 'typeof window.SteamClient?.OpenVR?.VROverlay?.ShowDashboard')
    out = Path(out).expanduser()
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    os.chmod(out, 0o600)
    print('Read-only dashboard snapshot saved to:', out)
    print('Review the snapshot before sharing; it can contain application titles.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='FrameWork diagnostics and local desktop control')
    parser.add_argument('command', choices=['preflight', 'close-debugger-forwards', 'doctor', 'snapshot', 'fan-probe', 'rpc', 'utility',
                                            'aux-restore'],
                        nargs='?', default='doctor')
    parser.add_argument('--stream', action='store_true', help='rpc: many requests over one connection')
    parser.add_argument('--kind', choices=['list-files', 'diagnostics', 'clipboard-get', 'clipboard-set'])
    parser.add_argument('--output', default=str(Path.home() / 'Downloads/FrameWork_dashboard_snapshot.json'))
    args = parser.parse_args()
    try:
        if args.command == 'rpc' and args.stream:
            asyncio.run(serve_stdio())
        elif args.command == 'rpc':
            raw = sys.stdin.buffer.readline(65537)
            if not raw.endswith(b'\n') or len(raw) > 65536:
                raise ValueError('Invalid desktop control request')
            print(json.dumps(asyncio.run(control_call(json.loads(raw))), ensure_ascii=False))
        elif args.command == 'utility':
            desktop_utility(args.kind)
        elif args.command == 'fan-probe':
            fan_probe()
        elif args.command == 'close-debugger-forwards':
            close_debugger_forwards()
        elif args.command == 'aux-restore':
            # Gives the aux button back to SteamVR (Controls maps it away while it runs).
            helper = Path(__file__).resolve().parent / 'native' / 'framework_input'
            if not helper.is_file():
                raise RuntimeError('The Controls helper is not installed')
            sys.exit(subprocess.run([str(helper), '--restore-aux'], check=False).returncode)
        else:
            asyncio.run(snapshot(args.output) if args.command == 'snapshot' else
                        preflight() if args.command == 'preflight' else diagnose())
    except DebuggerForwardsActive as exc:
        parser.exit(42, f'ERROR: {exc}\n')  # The PC installer prompts for the Frame password.
    except Exception as exc:
        parser.exit(1, f'ERROR: {exc}\n')
