"""公開するプラグインを実際のはじむで検証する。"""
import pathlib, subprocess, sys, tempfile, zipfile, csv
import xml.etree.ElementTree as ET

pkg=sys.argv[1]
exe=pathlib.Path(sys.argv[2]).resolve()
base=pathlib.Path.cwd()
src=base/pkg if (base/pkg/"example.jp").exists() else base
with tempfile.TemporaryDirectory() as tmp:
    d=pathlib.Path(tmp)
    payload=bytes(range(256))*4096
    (d/"input.bin").write_bytes(payload)
    (d/"data.csv").write_bytes('id,label\r\n2,"a,b"\r\n1,"日\n本"\r\n'.encode())
    (d/"bad.csv").write_bytes(b'a,b\n"oops')
    code=(src/"example.jp").read_text(encoding="utf-8")
    if pkg=="dataframe":
        (d/"non_utf8.csv").write_bytes(b"A,\xff")
        (d/"unchanged.csv").write_bytes(b"previous")
        code+="\n"+"\n".join([
            'P["read_csv"]("non_utf8.csv")',
            '表示(P["last_error"]() != "")',
            'P["write_csv"]([[]],"unchanged.csv")',
            '表示(P["last_error"]() != "")',
            '表示(P["write_csv"]([["😀","𒀀"]],"unicode.csv"))',
            '表示(P["read_csv"]("unicode.csv")[0][0]=="😀")'])
    file=d/"run.jp"
    file.write_text(code.replace("./hajimu_",base.as_posix()+"/hajimu_"),encoding="utf-8")
    r=subprocess.run([exe,file],cwd=d,timeout=90,capture_output=True,encoding="utf-8")
    expected=(src/"expected.txt").read_text(encoding="utf-8").splitlines()
    if pkg=="dataframe":
        expected+=["真"]*4
        assert (d/"unchanged.csv").read_bytes()==b"previous"
    if r.returncode or r.stdout.splitlines()!=expected:
        raise RuntimeError((r.returncode,r.stdout[:600],r.stderr[:900],expected))
    if pkg=="zip":
        assert (d/"copy.bin").read_bytes()==payload
        with zipfile.ZipFile(d/"a.zip") as z:
            assert z.read("sub/file.bin")==payload and z.testzip() is None
    if pkg=="test":
        root=ET.parse(d/"result.xml").getroot()
        assert root.get("failures")=="1" and len(root.findall("testcase"))==5
    if pkg=="dataframe":
        with (d/"out.csv").open(encoding="utf-8",newline="") as f:
            assert list(csv.reader(f))==[["id","label"],["2","a,b"],["1","日\n本"]]
    if pkg=="plot":
        for file in ["bar","line","scatter","hist","series"]:
            assert ET.parse(d/(file+".svg")).getroot().tag.endswith("}svg")
        assert "A &amp; B" in (d/"series.svg").read_text(encoding="utf-8")
    assert not list(d.glob(".hjp-*"))
    print("PASS",pkg)
