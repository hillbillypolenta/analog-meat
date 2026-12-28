#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile the audio parts for this PC and run their tests, all at once.

    python3 tests/run.py [geq glue smax limit width trans dyn meter]

Needs gcc and numpy, but no firmware. Add -v to see what each test measured."""
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src')
ALL = ['geq', 'glue', 'smax', 'limit', 'width', 'trans', 'dyn', 'meter']


def main():
    names = [a for a in sys.argv[1:] if a != '-v'] or ALL
    if set(names) - set(ALL):
        sys.exit(__doc__)
    failed = []
    with tempfile.TemporaryDirectory() as tmp:
        runs = {}
        for name in names:
            sources = [os.path.join(SRC, name + '.c')]
            if name == 'meter':                 # it borrows the limiter's peak filter
                text = open(os.path.join(SRC, 'limit.c')).read()
                sources.append(os.path.join(tmp, 'limit_pc.c'))
                with open(sources[-1], 'w') as f:
                    f.write(text.replace('\nstatic void limit_peaks', '\nvoid limit_peaks'))
            lib = os.path.join(tmp, name + '.so')
            subprocess.run(['gcc', '-O2', '-I', SRC, '-shared', '-fPIC', '-o', lib, *sources], check=True)
            log = open(os.path.join(tmp, name + '.txt'), 'w+')
            runs[name] = log, subprocess.Popen(
                [sys.executable, os.path.join(HERE, 'test_%s.py' % name), lib],
                stdout=log, stderr=subprocess.STDOUT)
        start = time.monotonic()
        for name, (log, process) in runs.items():
            bad = process.wait() != 0
            print('%-6s %s  (%.0f s)' % (name, 'FAILED' if bad else 'passed', time.monotonic() - start))
            if bad or '-v' in sys.argv:
                log.seek(0)
                print(log.read())
            if bad:
                failed.append(name)
    sys.exit('failed: ' + ' '.join(failed) if failed else 0)


if __name__ == '__main__':
    main()
