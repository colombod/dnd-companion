"""Stop the game endpoint in ROM, then replay an unacknowledged save.

This qualifies same-host crash recovery independently of successor election.
Run from the repo with the private party peer environment.
"""
import argparse
import json, os, subprocess, re, time
from pathlib import Path
from radio_hardware import Dial, associate, exchange, Ledger, REQUEST, FETCH, ACK
parser=argparse.ArgumentParser(description=__doc__)
for flag in ('port','interface','restore-network','founder','build','mac'):
    parser.add_argument('--'+flag, required=True)
for flag in ('ticket','associate','esptool','out'):
    parser.add_argument('--'+flag, required=True, type=Path)
args=parser.parse_args()
os.umask(0o077)
out=args.out
out.mkdir(mode=0o700)
port=args.port
interface=args.interface
mira=json.loads(args.ticket.read_text())
original_ip=subprocess.check_output(['ipconfig','getifaddr',interface],text=True).strip()
preferred=subprocess.check_output(['networksetup','-listpreferredwirelessnetworks',interface],text=True).splitlines()
restore=args.restore_network
known=mira['ssid'] in [v.strip() for v in preferred]
tool=args.esptool
base=[tool,'--chip','esp32s3','--port',port,'--no-stub']
dial=Dial(port)
held=False
try:
 status=dial.wait('build='+re.escape(args.build))
 assert f'active={args.founder} ' in status and 'TABLE players=6' in status and 'HOST active=1' in status
 associate(args,mira)
 req=int(re.search(r'TABLE players=6 request=(\d+) save=(?:0|3)\b',status)[1])+1
 ledger=Ledger(out/'dm.sqlite3')
 key=ledger.prepare(mira,req,15,-4)
 assert exchange(mira,REQUEST,req)==(1,0,0)
 if 'dimmed=1' in dial.command('STATUS'):dial.tap(180,45)
 dial.command('TURN 1')
 dial.wait(f'request={req} save=2')
 # Capture the already persisted roll but do not acknowledge it.
 first=exchange(mira,FETCH,req)
 assert ledger.receive(key,first)[0]
 ledger.db.close()
 print('First delivery',req,first,flush=True)
 os.close(dial.fd);dial=None
 held=True
 run=subprocess.run(base+['--after','no-reset','flash-id'],check=True,capture_output=True,text=True)
 assert args.mac.lower() in run.stdout.lower()
 try: exchange(mira,FETCH,req)
 except OSError: print('Original endpoint offline with host held in ROM',flush=True)
 else: raise AssertionError('Original host unexpectedly reachable')
 subprocess.run(base+['--after','hard-reset','flash-id'],check=True,capture_output=True);held=False
 time.sleep(5)
 dial=Dial(port)
 dial.wait('HOST active=1')
 associate(args,mira)
 second=exchange(mira,FETCH,req)
 assert first==second
 ledger=Ledger(out/'dm.sqlite3')
 assert not ledger.receive(key,second)[0]
 assert ledger.db.execute('SELECT COUNT(*) FROM saves WHERE die IS NOT NULL').fetchone() == (1,)
 ledger.db.close()
 exchange(mira,ACK,req)
 state=dial.wait(f'request={req} save=3')
 assert f'active={args.founder} ' in state and 'count=3' in state
 print('Same host resumed; duplicate suppressed; one result; three sheets',flush=True)
finally:
 if held:subprocess.run(base+['--after','hard-reset','flash-id'],capture_output=True)
 if dial:os.close(dial.fd)
 if not known:subprocess.run(['networksetup','-removepreferredwirelessnetwork',interface,mira['ssid']],capture_output=True)
 subprocess.run(['networksetup','-setairportnetwork',interface,restore],capture_output=True,timeout=45)
 for _ in range(25):
  if subprocess.run(['ipconfig','getifaddr',interface],capture_output=True,text=True).stdout.strip()==original_ip:break
  time.sleep(1)
 else:raise RuntimeError('Original Wi-Fi not verified')
 print('Original Mac Wi-Fi restored',flush=True)
