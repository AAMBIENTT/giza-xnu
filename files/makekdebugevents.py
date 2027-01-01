#!/usr/bin/env python3
# Python 3 rewrite: trace.codes file in, C table kd_events[] out.
import re, sys
if len(sys.argv) < 2:
    sys.exit(1)
rows = []
with open(sys.argv[1], 'rt', errors='replace') as f:
    for line in f:
        m = re.match(r'0x([0-9a-fA-F]+)\s+([^\s]*)', line)
        if m:
            rows.append((int(m.group(1), 16), m.group(2)))
print("typedef struct {\n        uint32_t   id;\n        const char *name;\n} kd_event_t;")
print("kd_event_t kd_events[] = {")
for r in sorted(rows, key=lambda x: x[0]):
    print('        {0x%x, "%s"},' % r)
print("};\n")
