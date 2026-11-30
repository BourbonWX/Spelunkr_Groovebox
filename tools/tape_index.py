#!/usr/bin/env python3
# Builds the TAPES index for the groovebox's archive sampler: every item of an archive.org collection with its audio
# files (MP3 only: a slice of one decodes on its own), their sizes and lengths. Run where archive.org is reachable:
#   python3 tools/tape_index.py attentionkmartshoppers > tapes.json
import json, sys, urllib.parse, urllib.request, time
coll = sys.argv[1] if len(sys.argv) > 1 else "attentionkmartshoppers"
def get(u):
    for t in range(4):
        try:
            with urllib.request.urlopen(u, timeout=60) as r: return json.load(r)
        except Exception as e:
            time.sleep(2 + t * 3); err = e
    raise err
q = urllib.parse.urlencode({"q": f"collection:{coll}", "fl[]": ["identifier", "title", "date"], "rows": 2000, "output": "json"}, doseq=True)
docs = get("https://archive.org/advancedsearch.php?" + q)["response"]["docs"]
tapes = []
for i, d in enumerate(sorted(docs, key=lambda d: d["identifier"])):
    m = get("https://archive.org/metadata/" + urllib.parse.quote(d["identifier"]))
    files = []
    for f in m.get("files", []):
        n = f.get("name", "")
        if not n.lower().endswith(".mp3"): continue
        try: size, length = int(f["size"]), float(f["length"]) if ":" not in str(f.get("length", "")) else None
        except Exception: continue
        if length is None:
            p = [float(x) for x in str(f["length"]).split(":")]; length = sum(v * 60 ** (len(p) - 1 - k) for k, v in enumerate(p))
        if length < 45 or size < 100000: continue
        files.append({"f": n, "b": size, "s": round(length, 1)})
    if files:
        tapes.append({"id": d["identifier"], "t": d.get("title") or d["identifier"], "d": str(d.get("date") or "")[:10], "files": files})
    print(f"{i + 1}/{len(docs)} {d['identifier']}: {len(files)}", file=sys.stderr)
json.dump({"collection": coll, "made": time.strftime("%Y-%m-%d"), "credit": "Attention K-Mart Shoppers, collected by Mark Davis, at the Internet Archive" if coll == "attentionkmartshoppers" else coll,
           "tapes": tapes}, sys.stdout, separators=(",", ":"))
