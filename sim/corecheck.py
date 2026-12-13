#!/usr/bin/env python3
"""The card for tb_core.v, and what is on it afterwards.
    corecheck.py make folder      corecheck.py check folder"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from fatimg import Card
what, d = sys.argv[1:3]
if what == 'make':
    hwt = open(os.path.join(HERE, '..', 'game', 'build', 'hwtest_sim.bin'), 'rb').read()
    c = Card().build({'machines': {'nextdosvault': {'games': {'hwtest.bin': hwt}}}, 'nextdosvault': {'nextdosvault.cfg': b'game=hwtest.bin\ngame_data=*\nautoload=1\n'}})
    open(os.path.join(d, 'card.txt'), 'w', newline='\n').write(''.join('%d %s\n' % (n, s.hex()) for n, s in sorted(c.s.items())))
else:
    c = Card()
    for l in open(os.path.join(d, 'card_after.txt')): n, s = l.split(); c.s[int(n)] = bytes.fromhex(s)
    log = c.read('/nextdosvault/nextdosvault.log')
    print(log)
    ok = log == b'Files: good\nPASS\n' and c.read('/nextdosvault/hwtest.tmp') is None and c.read('/nextdosvault/saves') is None
    print('GOOD' if ok else 'WRONG'); sys.exit(not ok)
