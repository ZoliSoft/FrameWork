#!/usr/bin/env python3
"""Records and summarizes hardware acceptance (docs/ACCEPTANCE_TESTS.md):

    tools/acceptance.py record CHECK pass|fail|skip [NOTE] [--build VERSION] [--date YYYY-MM-DD]
    tools/acceptance.py status            # per session: passed, failed, not yet tried
    tools/acceptance.py list [SESSION]    # each check with its latest result

Results go to docs/ACCEPTANCE_RESULTS.md, one table row per try. The build defaults to the
installed PC companion's version (the PC app updates both devices together), else this source's.
A check is accepted when its latest result is a pass.
"""
import argparse
import datetime
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CHECKLIST = ROOT / 'docs/ACCEPTANCE_TESTS.md'
RESULTS = ROOT / 'docs/ACCEPTANCE_RESULTS.md'
INSTALLED_PC = Path.home() / '.local/share/framework-pc/framework_pc.py'
SESSION = re.compile(r'^## ([A-Z]) · (.+)$')
CHECK = re.compile(r'^- \*\*([A-Z]-\d\d)\*\* (.+)$')
ROW = re.compile(r'^\| (\d{4}-\d\d-\d\d) \| ([^|]+) \| ([A-Z]-\d\d) \| (pass|fail|skip) \| (.*) \|$')
RESULTS_HEADER = '''# FrameWork acceptance results

One row per try of a check in [ACCEPTANCE_TESTS.md](ACCEPTANCE_TESTS.md), newest last, written by
`tools/acceptance.py record`. A check is accepted when its latest result is a pass.

| Date | Build | Check | Result | Note |
|---|---|---|---|---|
'''


def checklist(path=CHECKLIST):
    """{session letter: (title, {check id: text})}, in document order."""
    sessions, current, last = {}, None, None
    for line in path.read_text('utf-8').splitlines():
        if match := SESSION.match(line):
            current = match.group(1)
            sessions[current] = (match.group(2), {})
            last = None
        elif current and (match := CHECK.match(line)):
            last = match.group(1)
            sessions[current][1][last] = match.group(2)
        elif current and last and line.startswith('  ') and line.strip():
            sessions[current][1][last] += ' ' + line.strip()
        elif not line.strip() or line.startswith('#'):
            last = None
    return sessions


def results(path=RESULTS):
    """[(date, build, check, result, note)] in the order recorded."""
    if not path.exists():
        return []
    return [match.groups() for line in path.read_text('utf-8').splitlines() if (match := ROW.match(line))]


def latest(rows):
    return {row[2]: row for row in rows}


def default_build():
    for path in (INSTALLED_PC, ROOT / 'pc/framework_pc.py'):
        try:
            match = re.search(r"^VERSION = '([^']+)'$", path.read_text('utf-8'), re.MULTILINE)
        except OSError:
            continue
        if match:
            return match.group(1)
    return 'unknown'


def record(check, result, note='', build=None, date=None, path=RESULTS, sessions=None):
    sessions = checklist() if sessions is None else sessions
    known = {name for _title, checks in sessions.values() for name in checks}
    if check not in known:
        raise ValueError(f'{check} is not a check in ACCEPTANCE_TESTS.md')
    if result not in ('pass', 'fail', 'skip'):
        raise ValueError('the result is pass, fail or skip')
    build = (build or default_build()).strip()
    date = date or datetime.date.today().isoformat()
    if not re.fullmatch(r'\d{4}-\d\d-\d\d', date) or '|' in build or not build:
        raise ValueError('a date is YYYY-MM-DD and a build has no "|"')
    note = ' '.join(note.replace('|', '/').split())
    text = path.read_text('utf-8') if path.exists() else RESULTS_HEADER
    if not text.endswith('\n'):
        text += '\n'
    row = (date, build, check, result, note)
    path.write_text(text + '| ' + ' | '.join(row) + ' |\n', encoding='utf-8')
    return row


def status(sessions, rows):
    """[(letter, title, passed, failed, open)]"""
    last = latest(rows)
    out = []
    for letter, (title, checks) in sessions.items():
        states = [last[name][3] if name in last else None for name in checks]
        out.append((letter, title, states.count('pass'), states.count('fail'),
                    len(states) - states.count('pass') - states.count('fail')))
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest='command', required=True)
    add = commands.add_parser('record')
    add.add_argument('check')
    add.add_argument('result', choices=('pass', 'fail', 'skip'))
    add.add_argument('note', nargs='?', default='')
    add.add_argument('--build')
    add.add_argument('--date')
    commands.add_parser('status')
    show = commands.add_parser('list')
    show.add_argument('session', nargs='?', default='')
    args = parser.parse_args(argv)
    sessions = checklist()
    if args.command == 'record':
        try:
            row = record(args.check.upper(), args.result, args.note, args.build, args.date, sessions=sessions)
        except ValueError as exc:
            parser.error(str(exc))
        print('Recorded: ' + ' · '.join(part for part in row if part))
        return 0
    rows = results()
    if args.command == 'status':
        total = [0, 0, 0]
        for letter, title, passed, failed, unknown in status(sessions, rows):
            print(f'{letter}  {title[:44]:44} {passed:3} passed {failed:3} failed {unknown:3} open')
            total = [total[0] + passed, total[1] + failed, total[2] + unknown]
        print(f'   {"All":44} {total[0]:3} passed {total[1]:3} failed {total[2]:3} open')
        return 0
    last = latest(rows)
    for letter, (title, checks) in sessions.items():
        if args.session and letter != args.session.upper():
            continue
        print(f'{letter} · {title}')
        for name, text in checks.items():
            result = last.get(name)
            mark = f'{result[3]} ({result[1]}, {result[0]})' if result else 'open'
            print(f'  {name}  {mark:28} {text[:90]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
