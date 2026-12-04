"""Prepare the private recovery WLAN on a dedicated Linux radio. No host settings are changed."""
import argparse
import json
import os
from pathlib import Path
import re

from standby import save_checkpoint


def write_configs(ticket, directory, interface):
    if not re.fullmatch(r"[A-Za-z0-9_.-]{1,15}", interface):
        raise ValueError("Invalid dedicated Wi-Fi interface")
    group=bytes.fromhex(ticket["group"])
    name="Questwheel-"+group[:4].hex().upper()
    password=ticket["password"]
    if len(group)!=8 or ticket["ssid"]!=name or not re.fullmatch("[0-9a-f]{24}",password):
        raise ValueError("Invalid private table ticket")
    directory.mkdir(mode=0o700,exist_ok=False)
    ssid=name+"-R"
    hostapd=f"""interface={interface}
driver=nl80211
ssid={ssid}
hw_mode=g
channel=6
wpa=2
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
wpa_passphrase={password}
ap_isolate=0
"""
    dhcp=f"""interface={interface}
bind-interfaces
port=0
dhcp-range=192.168.49.20,192.168.49.40,255.255.255.0,1h
dhcp-option=3
dhcp-option=6
"""
    save_checkpoint(directory/"hostapd.conf",hostapd.encode())
    save_checkpoint(directory/"dnsmasq.conf",dhcp.encode())
    return ssid


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--ticket",type=Path,required=True)
    p.add_argument("--interface",required=True)
    p.add_argument("--out",type=Path,required=True)
    a=p.parse_args()
    os.umask(0o077)
    write_configs(json.loads(a.ticket.read_text()),a.out,a.interface)
    print("Private configuration saved. No interfaces were changed.")
