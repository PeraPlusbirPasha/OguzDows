"""Read-only observations for a disposable QEMU fixture, not native acceptance.

A loaded SIM property alone does not prove that the platform chose an SMS
subscription or brought up its default network. Never invent/select a line to
make a communications test pass. Android 15 no longer guarantees that the
legacy ``multi_sim_sms`` global mirrors SubscriptionManager, so it is retained
as evidence only. The installed app's native radio test checks the real SDK
value and must still send through the virtual modem before acceptance.
"""
import re


def snapshot(sim_state, sms_setting, connectivity):
    sim = sim_state.strip().upper()
    sms = sms_setting.strip()
    network = re.search(r'^\s*Active default network:\s*(\d+)\s*$', connectivity, re.MULTILINE)
    value = int(sms) if re.fullmatch(r'-?\d{1,10}', sms) else None
    return {
        'sim_state': sim[:80],
        'default_sms_subscription_setting': value,
        'active_default_network': int(network[1]) if network else None,
        # ``multi_sim_sms`` is a legacy settings mirror, not the authoritative
        # SubscriptionManager API used by SmsController. Its absence on a
        # current AVD is not permission to fabricate a selected subscription.
        # The later native outgoing-SMS test is the authoritative SDK/radio gate.
        'ready': bool({'LOADED', 'READY'}.intersection(sim.split(','))) and network is not None,
    }
