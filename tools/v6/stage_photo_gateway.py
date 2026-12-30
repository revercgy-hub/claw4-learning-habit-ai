"""Prepare a separate candidate. Does not install, restart, or copy any access credentials."""
import argparse
from pathlib import Path

def replace_once(text, before, after):
    if text.count(before) != 1:
        raise ValueError("Unexpected source layout: " + before)
    return text.replace(before, after)

def prepare(gateway, gate, backend, out):
    a = replace_once(gateway.read_text("utf8"),
                     "    routes.update((method,prefix+'accelerator/'+a) for a in actions)",
                     "    routes.update((method,prefix+'accelerator/'+a) for a in actions)\n"
                     "routes.add(('POST',prefix+'accelerator/photo'))")
    b = replace_once(gate.read_text("utf8"), r"(answers|checkin|cards\/review)$",
                     r"(answers|checkin|cards\/review|photo)$")
    # The device-only gateway is already provisioned and must never seed development users.
    main = replace_once((backend/'main.py').read_text('utf8'), '\nbootstrap()\n', '\ndb.create_schema()\n')
    proxy = (backend/'accelerator_proxy.py').read_text('utf8')
    if 'async def device_photo(' not in main or 'def forward_photo(' not in proxy:
        raise ValueError("Missing photo forwarding support")
    out.mkdir(mode=0o700, exist_ok=False)
    for name, text in [('gateway.py',a),('gate.cjs',b),('main.py',main),('accelerator_proxy.py',proxy)]:
        (out/name).write_bytes(text.encode())

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('gateway','gate','backend','out'):
        parser.add_argument('--'+name, type=Path, required=True)
    prepare(**vars(parser.parse_args()))
