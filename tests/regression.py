from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
plugin = (root / "hajimu_html.hjp").as_posix()


def run(code, expected):
    with tempfile.TemporaryDirectory(dir=root, prefix="html test ") as tmp:
        script = Path(tmp) / "run.jp"
        script.write_text(f'取り込む "{plugin}" として P\n' + code, encoding="utf-8")
        r = subprocess.run([binary.as_posix(), script.as_posix()], cwd=tmp, capture_output=True,
                           encoding="utf-8", timeout=30, env=None)
        lines = r.stdout.splitlines()
        assert not r.returncode and len(lines) == len(expected), (r, expected)
        for i, (actual, wanted) in enumerate(zip(lines, expected)):
            assert (bool(actual) if wanted is None else actual == wanted), (i, actual, wanted, r)

example = (root / "examples/quickstart.jp").read_text(encoding="utf-8")
run('''
変数 d = P["parse"]("<div><span></span><a href='測定 資料/試料.html'>資料</a></div>")
表示(P["内部HTML"](P["first"](d,"span")))
表示(P["attr"](P["先頭"](d,"a"),"href"))
表示(P["close"](d))
''', ["", "測定 資料/試料.html", "真"])
run(example.split("\n", 1)[1], ["はじむ", "/docs"])
run('''
変数 d = P["解析"]("<ul id='items'><li class='a b'>一 &amp; 二<li data-x='en-US'>三<b>!</b><li class='a'></ul>")
変数 u = P["first"](d,"UL#items")
変数 x = P["子孫先頭"](u,":scope > li.b + li[data-x|=en]")
表示(P["テキスト"](x))
表示(P["text"](P["previous"](x)))
表示(P["tag"](P["親"](x)))
表示(P["inner_html"](x))
表示(P["outer_html"](P["find_first"](x,"b")))
表示(P["tag"](P["次"](x)))
表示(P["属性一覧"](x))
表示(P["attr"](x,"DATA-X"))
表示(P["属性"](x,"missing"))
表示(P["matches"](x,"li:nth-child(2n):not(.a):is(li,b)"))
表示(P["一致"](x,"li:nth-last-of-type(2)[data-x^='EN' i][data-x$=US][data-x*=n-]"))
表示(P["select"](d,"li.a, #items li ~ li:last-child"))
表示(P["find"](u,"li:first-child,li:empty"))
表示(P["children"](u))
表示(P["検索"](d,"aside"))
表示(P["先頭"](d,"aside"))
表示(P["エラー"]())
表示(P["tag"](P["root"](d)))
表示(P["select"](d,"ul:has(> li b), li:has(> b)"))
表示(P["select"](d,"ul:has(> b)"))
表示(P["text"](d))
表示(P["close"](u))
表示(P["URL解決"]("https://example.invalid/a/b","../c"))
表示(P["close"](d))
表示(P["text"](x))
表示(P["last_error"]())
表示(P["閉じる"](d))
''', ["三!", "一 & 二", "ul", "三<b>!</b>", "<b>!</b>", "li", "[[data-x, en-US]]",
      "en-US", "null", "真", "真", "[3, 5]", "[3, 5]", "[3, 2, 5]", "[]", "null", "",
      "html", "[1, 2]", "[]", "null", "null", "https://example.invalid/c", "真", "null", None, "null"])

for css in ["", "#", "div >", "li:unknown", "a[", "a,", "li:nth-child(2n+)", "p:not()", "a" * 4097,
            "li:nth-child(1 2)", "p:nth-child(o dd)", "p:nth-child(2 n+1)", "p:nth-child( )"]:
    run(f'''
変数 d = P["parse"]("<p>ok</p>")
表示(P["select"](d,"{css}"))
表示(P["エラー"]())
表示(P["text"](P["first"](d,"p")))
''', ["null", None, "ok"])
run('表示(P["parse"](""))\n表示(P["エラー"]())', ["null", None])
source = "<html><body><p>本文</p><p>二</p></body></html>"
size = len(source.encode("utf-8"))
run(f'''
変数 d = P["制限付き解析"]("{source}",{size},4,3)
表示(P["整形テキスト"](P["root"](d)))
表示(P["text"](P["first"](d,"p:nth-child( 2n + 1 )")))
表示(P["text"](P["first"](d,"p:is(:nth-child( 2 ))")))
表示(P["close"](d))
''', ["本文 二","本文","二","真"])
for limit in [f"{size-1},4,3", f"{size},3,3", f"{size},4,2", "0,1,1", "100,0,1", "100,5,257"]:
    run(f'''
表示(P["parse_limited"]("{source}",{limit}))
表示(P["last_error"]())
変数 d = P["parse_limited"]("{source}",{size},4,3)
表示(P["clean_text"](P["root"](d)))
表示(P["close"](d))
''', ["null", None,"本文 二","真"])
run('''
変数 d = P["parse"]("<div>  A<b>B</b><br>C   D<!-- note --><script>code</script><style>css</style><span hidden>omit</span><template>ignored</template><p>日本語 &amp; 文</p>末尾</div>")
変数 elem = P["first"](d,"div")
表示(P["clean_text"](elem))
表示(P["整形テキスト"](P["first"](d,"script")))
表示(P["text"](P["first"](d,"script")))
P["閉じる"](d)
表示(P["clean_text"](elem))
表示(P["エラー"]())
''', ["AB C D 日本語 & 文 末尾", "", "code", "null", None])
items = "<b></b><i></i><i></i>" * 1000
run(f'''
変数 d = P["parse"]("<div>{items}</div>")
表示(長さ(P["select"](d,"div > :nth-child(odd)")))
表示(長さ(P["検索"](d,"div > i:nth-last-of-type(2n)")))
表示(長さ(P["select"](d,"div > b:nth-of-type(-n+5)")))
表示(P["close"](d))
''', ["1500","1000","5","真"])
print("PASS HTML parsing limits, clean text, traversal, CSS, invalid syntax and handle lifetime")
