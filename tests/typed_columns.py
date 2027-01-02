"""Independent SQLite oracle; tests call the public plugin through a real interpreter."""
import csv
import json
from pathlib import Path
import random
import sqlite3
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
runtime = Path(sys.argv[1]).resolve()
rng = random.Random(20270102)
count = 15007
batch = 293
schema = [["name", "string", ""], ["length", "number", "mm"], ["present", "bool", ""]]
# Exact binary fractions make this an exact comparison, not a tolerance or JSON formatting test.
names = ["", "あ", "二\n行", "a,b", 'a"b', "a\tb", None]
rows = [(rng.choice(names), None if n % 7 == 0 else (rng.randrange(-2000, 2000) / 8),
         [True, False, None][n % 3]) for n in range(count)]
rows[10] = ("all-null", None, False)
rows[20] = ("zero-only", 0, True)
right = [("あ",), ("",), ("あ",), (None,), ('a"b',)]
db = sqlite3.connect(":memory:")
db.executescript("CREATE TABLE l (id INTEGER PRIMARY KEY,k TEXT,v REAL,p INTEGER);CREATE TABLE r(id INTEGER PRIMARY KEY,k TEXT);")
db.executemany("INSERT INTO l VALUES(?,?,?,?)", [(i, *row) for i, row in enumerate(rows)])
db.executemany("INSERT INTO r VALUES(?,?)", list(enumerate(row[0] for row in right)))
modes = {"left":"LEFT JOIN","inner":"INNER JOIN"}
pairs = {k:db.execute(f"SELECT l.id,r.id FROM l {mode} r ON l.k=r.k ORDER BY l.id,r.id").fetchall()
         for k,mode in modes.items()}
def groups(): return db.execute("SELECT k,COUNT(v),COUNT(*)-COUNT(v),SUM(v) FROM l GROUP BY k ORDER BY MIN(id)").fetchall()
def lit(v): return json.dumps(v, ensure_ascii=False, allow_nan=False)
def assert_values(jp, expr, values):
    jp.append(f"var candidate = {expr}")
    jp.append(f'print(len(candidate)=={len(values)})')
    for i, value in enumerate(values):
        if isinstance(value, tuple):
            for c,x in enumerate(value): jp.append(f"print(candidate[{i}][{c}]=={lit(x)})")
        else: jp.append(f"print(candidate[{i}]=={lit(value)})")
def refuse(jp,expr):
    jp.append(expr)
    jp.append('print(P["last_error"]()!="")')

with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    jp = [f'取り込む "{(root/"hajimu_dataframe.hjp").as_posix()}" として P',
          f'var t=P["typed_create"]({lit(schema)})',
          'var gen=0']
    for ext,delimiter in [("csv",","),("tsv","\t")]:
        with (d/f"x.{ext}").open("w",encoding="utf-8-sig",newline="") as f:
            w=csv.writer(f,delimiter=delimiter);w.writerow([s[0] for s in schema])
            for row in rows:
                w.writerow(["<NA>" if x is None else ("true" if x is True else "false" if x is False else x) for x in row])
        jp += [f'var f=P["open_delimited"]("x.{ext}",{lit(delimiter)})']
        for off in range(0,count,batch):
            jp += [f'var state=P["typed_ingest"](t,gen,f,{batch},"<NA>")', 'gen=gen+1',
                   f'print(state[0]==gen and state[1]=={min(batch,count-off)})']
        jp += ['var eof=P["typed_ingest"](t,gen,f,1,"<NA>")','print(eof[0]==gen and eof[1]==0)',
               'print(P["close_csv"](f))']
        for name,idx in [('name',0),('length',1),('present',2)]:
            for offset in [0,2999,count-10]:
                assert_values(jp,f'P["typed_range"](t,gen,"{name}",{offset},10)',[r[idx] for r in rows[offset:offset+10]])
        assert_values(jp,'P["typed_group_sum"](t,"name","length")',groups())
        if ext=='csv':
            jp += ['print(P["typed_close"](t))',f't=P["typed_create"]({lit(schema)})','gen=0']
    jp += ['var r=P["typed_create"]([["key","string",""]])',f'print(P["typed_append"](r,0,{lit(right)})==1)']
    for mode,expected in pairs.items():
        jp += [f'var joins=P["typed_join_pairs"](t,"name",r,"key","{mode}")',f'print(len(joins)=={len(expected)})']
        # Row IDs are below 2^16. Even the older runtime encodes these exact integers losslessly.
        jp.append('print(json_encode(joins))')
    jp += ['var before=P["typed_info"](t)', 'print(P["typed_patch"](t,gen,"length",[[0,0],[20,null],[14900,123.5]])==gen+1)',
           'gen=gen+1','var after=P["typed_info"](t)','print(after[1]==15007 and after[2][1][2]=="mm")',
           'print(after[2][0][3]==before[2][0][3] and after[2][2][3]==before[2][2][3] and after[2][1][3]==gen)']
    db.executemany("UPDATE l SET v=? WHERE id=?",[(0,0),(None,20),(123.5,14900)])
    assert_values(jp,'P["typed_group_sum"](t,"name","length")',groups())
    for expr in ['P["typed_append"](t,gen,[["new",3,true],["bad","3",true]])',
                 'P["typed_patch"](t,gen-1,"length",[[0,9]])',
                 'P["typed_patch"](t,gen,"length",[[0,1],[0,2]])',
                 'P["typed_patch"](t,gen,"length",[[0,9],[15007,0]])',
                 'P["typed_patch"](t,gen,"length",[[0,9],[1,"4"]])',
                 'P["typed_range"](t,gen,"length",0,4097)',
                 'P["typed_join_pairs"](t,"length",r,"key","left")',
                 'P["typed_create"]([["x","number","m"],["x","string",""]])',
                 'P["typed_group_sum"](t,"name","present")']:
        refuse(jp,expr)
    jp += ['print(P["typed_range"](t,gen,"length",0,1)[0]==0)', 'print(P["typed_info"](t)[1]==15007)',
           'var meter=P["typed_create"]([["x","number","m"]])']
    refuse(jp,'P["typed_join_pairs"](t,"length",meter,"x","inner")')
    # All matching keys in the proper unit could expand quadratically: reject before publishing output.
    jp += ['var d=P["typed_create"]([["x","number",""]])', 'var dup=[]','var k=0','while k<257:',
           '    追加(dup,[1])','    k=k+1','end','print(P["typed_append"](d,0,dup)==1)']
    refuse(jp,'P["typed_join_pairs"](d,"x",d,"x","inner")')
    (d/"bad.csv").write_text("name,length,present\nok,5,true\nbad, 5,true",encoding="utf-8")
    jp += ['var bad=P["open_delimited"]("bad.csv",",")']
    refuse(jp,'P["typed_ingest"](t,gen,bad,2,"<NA>")')
    refuse(jp,'P["typed_ingest"](t,gen,bad,2,"<NA>")')
    jp += ['print(P["close_csv"](bad))','print(P["typed_info"](t)[1]==15007)','print(P["typed_close"](meter))',
           'print(P["typed_close"](r))','print(P["typed_close"](d))','print(P["typed_close"](t))']
    refuse(jp,'P["typed_info"](t)')
    program=d/'audit.jp';program.write_text("\n".join(jp)+"\n",encoding="utf-8")
    out=subprocess.run([runtime,program],cwd=d,stdout=subprocess.PIPE,stderr=subprocess.PIPE,encoding="utf-8",timeout=90)
    checks=[line.strip() for line in jp if line.strip().startswith('print(')]
    lines=out.stdout.splitlines()
    pair_results = iter([pairs["left"], pairs["inner"]])
    for i, line in enumerate(checks):
        if line == 'print(json_encode(joins))' and i < len(lines):
            assert [tuple(pair) for pair in json.loads(lines[i])] == next(pair_results)
            lines[i] = "真"
    if lines!=["真"]*len(checks) or out.returncode:
        bad=next((i for i,v in enumerate(lines) if v!="真"), min(len(checks)-1,len(lines)))
        raise AssertionError((bad,checks[bad] if bad<len(checks) else None,lines[max(0,bad-2):bad+3],out.stderr[-1400:]))
db.close()
print(f"PASS typed columns: {2*count} imported rows, {sum(map(len,pairs.values()))} independently selected join pairs, {len(checks)} checks")
