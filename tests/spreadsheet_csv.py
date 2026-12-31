import csv
from pathlib import Path
import subprocess
import sys
import tempfile
import json

runtime=Path(sys.argv[1]).resolve()
plugin=Path(__file__).resolve().parents[1]/"hajimu_dataframe.hjp"
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    table=[["name","v"],["=1+1",-2],["+7","-5"],["\t@SUM(1,2)","日本語"],["  =2","\n,\"x"],["",0.125],["＝1","normal"]]
    src=root/"sheet.jp"
    src.write_text(f'''取り込む "{plugin}" として D
var tab = {json.dumps(table,ensure_ascii=False)}
print(D["表計算用CSV"](tab,"safe.csv"))
print(D["write_csv"](tab,"normal.csv"))
''',encoding="utf8")
    result=subprocess.run([runtime,src],cwd=root,check=True,text=True,capture_output=True,timeout=20)
    assert not result.stderr and result.stdout.splitlines()==["真","真"],result
    def parse(name):
        with (root/name).open(encoding="utf8",newline="") as f:return list(csv.reader(f))
    normal=[[str(x) for x in row] for row in table]
    safe=[["'"+x if isinstance(x,str) and x else str(x) for x in row] for row in table]
    assert parse("normal.csv")==normal
    assert parse("safe.csv")==safe
    assert not list(root.glob(".hjp-*"))
print("PASS explicit text-prefix spreadsheet export: formulas, numeric signs, quotes, newlines and Unicode")
