import json, os, sys, time
mode = sys.argv[1]
for line in sys.stdin:
    q = json.loads(line)
    if q["op"] == "version":
        r = {"tzdata": "2025b", "impl": "fault-" + mode}
    elif q["op"] == "zones":
        r = {"zones": ["Europe/London"]}
    else:
        if mode == "crash" and q["op"] == "l2u" and q["zone"] == "Europe/London":
            os._exit(3)
        if mode == "hang" and q["zone"] == "Asia/Kolkata":
            time.sleep(1000)
        n = len(q.get("t") or q.get("local"))
        r = {"r": [[0, "X", False] if q["op"] == "u2l" else {"default": 0, "earlier": 1} for _ in range(n)]}
    print(json.dumps(r), flush=True)
