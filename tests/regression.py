from pathlib import Path
import subprocess
import sys
import shutil
import tempfile

binary = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
plugin = (root / "hajimu_html.hjp").as_posix()


def run(code, expected):
    with tempfile.TemporaryDirectory(dir=root, prefix="html test ") as tmp:
        script = Path(tmp) / "run.jp"
        if code.startswith("取り込む "):
            shutil.copyfile(plugin, Path(tmp) / Path(plugin).name)
        else:
            code = f'取り込む "{plugin}" として P\n' + code
        script.write_text(code, encoding="utf-8")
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
workflow = (root / "examples/workflow.jp").read_text(encoding="utf-8")
run(workflow, [
    "[地点, 気温 / 最高, 気温 / 最低]",
    "[[[地点, 東], [気温 / 最高, 26], [気温 / 最低, 18]], [[地点, 西], [気温 / 最高, 28], [気温 / 最低, null]]]",
    "[18, null]", "[東の観測所, 西の観測所]", "[E, null]",
    "[[[単位], [度]], [[測定時刻], [朝, 夕]]]",
])
advanced = (root / "examples/advanced.jp").read_text(encoding="utf-8")
run(advanced, [
    "[[lang, ja], [title, 理科資料室], [description, 授業用の資料]]",
    "https://example.invalid/course/",
    "[[第1回, https://example.invalid/course/files/01.pdf]]",
    "[[link, href, https://example.invalid/course/book.css, stylesheet], "
    "[img, src, https://example.invalid/course/cover.png, 表紙]]",
    "[GET, https://example.invalid/course/search, application/x-www-form-urlencoded]",
    "[[q, 光], [grade, 2], [pdf, on]]",
])
table_sample = (root / "README.md").read_text(encoding="utf-8").split("```jp\n")[2].split("```")[0]
run(table_sample.split("\n", 1)[1], ["[[東, 速報], [東, 確報]]", "[[確報, https://example.org/data.csv]]"])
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
table = ("<table id='main'><caption>表題</caption>"
         "<thead><tr><th rowspan='2'>地域</th><th colspan=' 2 '>資料</th></tr>"
         "<tr><th>名前</th><th>数</th></tr></thead>"
         "<tbody><tr><th rowspan='0'>東</th><td><a href='../a'> A<br>B </a></td><td>1</td></tr>"
         "<tr><td colspan='2'>前<table><tr><td>別表</td></tr></table>後</td></tr></tbody>"
         "<tbody><tr><td rowspan='5'>西</td><td></td></tr></tbody>"
         "<tfoot><tr><td colspan='3'>計<span hidden>除外</span></td></tr></tfoot></table>")
run(f'''
変数 d = P["parse"]("{table}")
変数 t = P["first"](d,"#main")
変数 data = P["表データ"](t)
表示(data)
変数 cells = P["table_cells"](t)
表示(cells[0][0] == cells[1][0])
表示(cells[0][1] == cells[0][2])
表示(cells[2][0] == cells[3][0])
表示(P["attr"](cells[0][1],"colspan"))
表示(P["tag"](cells[2][1]))
表示(P["リンク一覧"](cells[2][1],"https://example.org/info/"))
表示(P["table_rows"](P["find_first"](t,"table")))
表示(P["表セル"](cells[0][0]))
表示(P["エラー"]())
表示(P["close"](d))
表示(data[3][1])
表示(P["text"](cells[2][1]))
表示(P["table_rows"](t))
表示(P["links"](t,"https://example.org/"))
''', ["[[地域, 資料, 資料], [地域, 名前, 数], [東, A B, 1], [東, 前 後, 前 後], [西, , null], [計, 計, 計]]",
      "真","真","真"," 2 ","td","[[A B, https://example.org/a]]","[[別表]]","null",None,
      "真","前 後","null","null","null"])
run('''
変数 d = P["parse"]("<table></table><table><tr><td rowspan='2' colspan='2'>A</td><td>B</td></tr><tr></tr><tr><td>C</td></tr></table>")
表示(P["table_rows"](P["first"](d,"table")))
変数 t = P["first"](d,"table + table")
表示(P["table_rows"](t))
変数 cells = P["表セル"](t)
表示(cells[1][1] == P["find_first"](t,"td"))
表示(is_null(cells[1][2]))
表示(P["close"](d))
''', ["[]","[[A, A, B], [A, A, null], [C, null, null]]","真","真","真"])

for rows in [
    "<tr><td colspan='0'>A</td></tr>", "<tr><td colspan='1001'>A</td></tr>",
    "<tr><td rowspan='-1'>A</td></tr>", "<tr><td rowspan='2x'>A</td></tr>",
    "<tr><td rowspan='65535'>A</td></tr>", "<tr><td colspan=' '>A</td></tr>",
    "<tr><td>A</td><td rowspan='2'>B</td></tr><tr><td colspan='2'>C</td></tr>",
    "<tr><td colspan='1000'>A</td></tr>" + "<tr></tr>" * 100,
]:
    run(f'''
変数 d = P["parse"]("<table>{rows}</table>")
変数 t = P["first"](d,"table")
表示(P["table_cells"](t))
表示(P["last_error"]())
表示(P["表データ"](t))
表示(P["エラー"]())
表示(P["tag"](t))
表示(P["close"](d))
''', ["null",None,"null",None,"table","真"])
run(f'''
変数 d = P["parse"]("<table><tr><td colspan='1000'>{'a' * 17000}</td></tr></table>")
変数 t = P["first"](d,"table")
表示(P["table_rows"](t))
表示(P["last_error"]())
表示(長さ(P["table_cells"](t)))
表示(P["close"](d))
''', ["null",None,"1","真"])

anchors = ("<div><a href=' ../a?x=1&amp;y=2 '>一 <b>二</b><i hidden>不可</i></a>"
           "<a href='//cdn.example.org/img'>画像</a><a href='日 本'>資料</a>"
           "<a href='#part'>章</a><a href='#part'>再掲</a>"
           "<span hidden><a href='/hidden'>非表示</a></span><a href=''></a><a>なし</a>"
           "<a href='javascript:void(0)'>実行</a><a href='mailto:a@example.org'>メール</a>"
           "<a href='https://u:p@example.org/'>認証</a></div>")
run(f'''
変数 d = P["解析"]("{anchors}")
変数 elem = P["先頭"](d,"div")
変数 base = "https://example.org/x/index.html"
表示(P["links"](elem,base))
表示(P["リンク一覧"](P["first"](d,"a"),base))
表示(P["links"](P["first"](d,"span"),base))
表示(P["links"](elem,"/relative"))
表示(P["エラー"]())
表示(P["links"](elem,"file:///data"))
表示(P["links"](elem,"https://user@example.org/"))
表示(P["閉じる"](d))
''', ["[[一 二, https://example.org/a?x=1&y=2], [画像, https://cdn.example.org/img], "
      "[資料, https://example.org/x/%E6%97%A5%20%E6%9C%AC], [章, https://example.org/x/index.html#part], "
      "[再掲, https://example.org/x/index.html#part]]",
      "[[一 二, https://example.org/a?x=1&y=2]]","[]","null",None,"null","null","真"])
many = "<a href='#part'>資料</a>" * 2100
run(f'''
変数 d = P["parse"]("<div>{many}</div>")
変数 t = P["first"](d,"div")
表示(P["links"](t,"https://example.org/{'a' * 8000}"))
表示(P["last_error"]())
表示(長さ(P["リンク一覧"](t,"https://example.org/")))
表示(P["close"](d))
''', ["null","リンク抽出上限","2100","真"])
page = ("<html lang='en'><head><title>  A &amp;  B </title><base href='../assets/'>"
        "<base href='https://ignored.invalid/'><meta charset='utf-8'>"
        "<meta property='OG:Image' content='a.png'><meta property='og:image' content='b.png'>"
        "<meta name='Keywords' content='a &amp; b'><meta name='absent'>"
        "<link rel='canonical' href='/post'><script src='//cdn.example.org/main.js'></script></head>"
        "<body><a href='p?x=1&amp;y=2'>ページ</a><a href='javascript:void(0)'>無視</a>"
        "<img src='日 本.jpg' alt='風景'><img src='data:image/png;base64,xyz'>"
        "<div hidden><img src='x.png'><a href='/a'>非表示</a></div>"
        "<video src='clip.mp4' poster='thumb.jpg'></video><object data='/a.pdf' type='application/pdf'></object>"
        "<img src='https://user@example.org/private'><script>ignored</script></body></html>")
run(f'''
変数 doc = P["parse"]("{page}")
変数 url = "https://example.org/post/index.html"
表示(P["metadata"](doc))
表示(P["base_url"](doc,url))
表示(P["page_links"](doc,url))
表示(P["links"](P["root"](doc),url))
変数 items = P["resources"](doc,url)
表示(長さ(items))
表示(items)
表示(P["resources"](doc,"file:///tmp/"))
表示(P["page_links"](doc,"https://user@example.org/"))
表示(P["base_url"](doc,"/local"))
表示(P["metadata"](P["root"](doc)))
表示(P["close"](doc))
表示(items[0][2])
表示(P["メタ情報"](doc))
表示(P["エラー"]())
''', ["[[lang, en], [title, A & B], [charset, utf-8], [og:image, a.png], [og:image, b.png], [keywords, a & b]]",
      "https://example.org/assets/","[[ページ, https://example.org/assets/p?x=1&y=2]]",
      "[[ページ, https://example.org/post/p?x=1&y=2]]","6",
      "[[link, href, https://example.org/post, canonical], [script, src, https://cdn.example.org/main.js, ], "
      "[img, src, https://example.org/assets/%E6%97%A5%20%E6%9C%AC.jpg, 風景], "
      "[video, src, https://example.org/assets/clip.mp4, ], [video, poster, https://example.org/assets/thumb.jpg, ], "
      "[object, data, https://example.org/a.pdf, application/pdf]]",
      "null","null","null","null","真","https://example.org/post","null",None])
run('''
変数 d = P["parse"]("<head><base href='javascript:bad'><base href='https://other.example/'></head><body><a href='one'>1</a></body>")
変数 url = "https://example.org/index"
表示(P["基準URL"](d,url))
表示(P["ページリンク"](d,url))
表示(P["リソース一覧"](d,url))
表示(P["metadata"](d))
表示(P["close"](d))
''', ["https://example.org/index","[[1, https://example.org/one]]","[]","[]","真"])

form = ("<head><base href='/api/'></head><body><input form='f' name='before' value='0'>"
        "<form id='f' method='POST' action='save#end' enctype='multipart/form-data'>"
        "<input name='token' type='hidden' value='a&amp;b'><input type='password' name='secret' value='omit'>"
        "<input name='photo' type='file'><input name='none' disabled><input value='no name'>"
        "<input type='radio' checked name='r' value='A'><input type='radio' checked name='r' value='B'>"
        "<input type='radio' name='r' value='unchecked'>"
        "<input type='checkbox' checked name='ok'><input type='checkbox' name='omit'>"
        "<fieldset disabled><legend><input name='legend' value='yes'></legend>"
        "<input name='disabled'><legend><input name='late'></legend></fieldset>"
        "<select name='list' multiple><option selected value='1'>A</option>"
        "<optgroup disabled><option selected>skip</option></optgroup>"
        "<option selected disabled>disabled</option><option selected>  B   C </option></select>"
        "<select name='default'><option disabled>none</option><option>first</option></select>"
        "<select name='none' size='2'><option>first</option></select>"
        "<select name='last'><option selected>A</option><option selected>B</option></select>"
        "<textarea name='note'>a &amp; b</textarea><input name='empty'>"
        "<input name='sub' type='submit'><button name='sub2'>submit</button>"
        "<input name='else' form='other' value='Z'></form>"
        "<input name='after' value='9' form='f'><form id='other'></form></body>")
run(f'''
変数 d = P["parse"]("{form}")
変数 f = P["first"](d,"#f")
変数 url = "https://example.org/start?q=1#view"
表示(P["form_target"](f,url))
変数 pairs = P["form_fields"](f)
表示(長さ(pairs))
表示(pairs)
変数 g = P["first"](d,"#other")
表示(P["フォーム項目"](g))
表示(P["フォーム送信先"](g,url))
表示(P["form_fields"](P["root"](d)))
表示(P["form_target"](f,"data:invalid"))
表示(P["close"](d))
表示(P["form_fields"](f))
表示(P["last_error"]())
''', ["[POST, https://example.org/api/save, multipart/form-data]","12",
      "[[before, 0], [token, a&b], [r, B], [ok, on], [legend, yes], [list, 1], [list, B C], "
      "[default, first], [last, B], [note, a & b], [empty, ], [after, 9]]",
      "[[else, Z]]","[GET, https://example.org/start?q=1, application/x-www-form-urlencoded]",
      "null","null","真","null",None])
for attrs in ("action='javascript:alert(0)'","action='https://user:pw@example.org/'",
              "method='dialog'","enctype='text/xml'"):
    run(f'''
変数 d = P["parse"]("<form {attrs}></form>")
変数 f = P["first"](d,"form")
表示(P["form_target"](f,"https://example.org/"))
表示(P["エラー"]())
表示(P["form_fields"](f))
表示(P["close"](d))
''', ["null",None,"[]","真"])
records = ("<table><tr><th>区分</th><th>A</th><th>A</th><th></th><th>A#2</th></tr>"
           "<tr><th scope='row' rowspan='2'>一</th><td>1</td><td>2</td><td></td><td>3</td></tr>"
           "<tr><td colspan='2'> 4 <span hidden>無視</span><b>件</b></td></tr>"
           "<tfoot><tr><td colspan='8'>脚注</td></tr></tfoot></table>")
run(f'''
変数 d = P["parse"]("{records}")
変数 t = P["first"](d,"table")
表示(P["table_headers"](t))
表示(長さ(P["table_rows"](t)[0]))
変数 rows = P["table_records"](t)
表示(長さ(rows))
表示(rows[0])
表示(P["table_column"](t,"A#2"))
表示(P["table_column"](t,"列4"))
表示(P["表列"](t,"不明"))
表示(P["last_error"]())
表示(P["table_headers"](d))
表示(P["table_records"](P["first"](d,"td")))
表示(P["close"](d))
表示(rows[1])
表示(P["table_column"](t,"A"))
''', ["[区分, A, A#2, 列4, A#2#2]","8","2","[[区分, 一], [A, 1], [A#2, 2], [列4, ], [A#2#2, 3]]",
      "[2, 4 件]","[, null]","null","指定した列がありません","null","null","真",
      "[[区分, 一], [A, 4 件], [A#2, 4 件], [列4, null], [A#2#2, null]]","null"])
run('''
変数 d = P["parse"]("<table><tr><td>値</td></tr><tr><td>次</td></tr></table><table id='empty'></table><table id='scoped'><tr><th scope='row'>東</th></tr></table>")
変数 t = P["first"](d,"table")
表示(P["table_headers"](t))
表示(P["table_column"](t,"列1"))
表示(P["table_records"](P["first"](d,"#empty")))
表示(P["table_records"](P["first"](d,"#scoped")))
表示(P["close"](d))
''', ["[列1]","[値, 次]","[]","[[[列1, 東]]]","真"])
run(f'''
変数 d = P["parse"]("<table><thead><tr><th>{'h' * 17000}</th></tr></thead>{'<tr><td>x</td></tr>' * 1000}</table>")
変数 t = P["first"](d,"table")
表示(P["table_records"](t))
表示(P["エラー"]())
表示(長さ(P["table_rows"](t)))
表示(P["close"](d))
''', ["null","抽出文字列が16 MiBを超えます","1001","真"])
run('''
変数 d = P["parse"]("<div><p data-k='A&amp;B'>一<br>二</p><p data-k=''>三<i hidden>無視</i></p><p>四</p></div>")
表示(P["select_texts"](d,"p, p[data-k]"))
表示(P["select_attrs"](d,"p","DATA-K"))
表示(P["select_attrs"](d,"aside","id"))
表示(P["select_texts"](d,"p:unknown"))
表示(P["エラー"]())
表示(P["select_attrs"](d,"p","bad name"))
表示(P["select_attrs"](d,"p",""))
表示(P["select_texts"](P["root"](d),"p"))
表示(P["close"](d))
表示(P["select_attrs"](d,"p","id"))
''', ["[一 二, 三, 四]","[A&B, , null]","[]","null",None,"null","null","null","真","null"])
dl = ("<dl><dt>光</dt><dt>light</dt><dd> 可視 <b>光</b></dd><dd>波</dd>"
      "<div><dt>時刻</dt><dd>朝<dl><dt>内側</dt><dd>省略</dd></dl>夕</dd></div>"
      "<div><dt>備考</dt><dd></dd></div></dl>")
run(f'''
変数 d = P["parse"]("{dl}")
変数 item = P["first"](d,"dl")
表示(P["definitions"](item))
表示(P["定義一覧"](P["find_first"](item,"dl")))
表示(P["definitions"](P["first"](d,"dt")))
表示(P["close"](d))
表示(P["definitions"](item))
''', ["[[[光, light], [可視 光, 波]], [[時刻], [朝 夕]], [[備考], []]]",
      "[[[内側], [省略]]]","null","真","null"])
for invalid in ("<dd>x</dd>", "<dt>x</dt>", "<div><dt>x</dt></div><div><dd>y</dd></div>"):
    run(f'''
変数 d = P["parse"]("<dl>{invalid}</dl>")
表示(P["definitions"](P["first"](d,"dl")))
表示(P["last_error"]())
表示(P["close"](d))
''', ["null", None, "真"])
print("PASS HTML limits, tables, header records, CSS columns, definitions, links, metadata, resources, forms, clean text, CSS and handle lifetime")


# Report markup is rebuilt, not returned as untrusted original HTML/XML.
import json
def arg(s):return json.dumps(s,ensure_ascii=False)
def markup_call(name,content,wanted):
    run(f'表示(P["{name}"]({arg(content)}))', [wanted])
markup_call("HTMLエスケープ", "<資料> & \"'","&lt;資料&gt; &amp; &quot;&#39;")
markup_call("report_html", "<table class='x'><tr><td>資料 &amp; &lt;値&gt;</td></tr></table><script>discard</script>",
            "<table><tr><td>資料 &amp; &lt;値&gt;</td></tr></table>")
markup_call("report_html", "<p data-note='omit'>説明<strong>強調</strong></p><img src='missing.png'>",
            "<p>説明<strong>強調</strong></p>")
svg='<svg xmlns="http://www.w3.org/2000/svg"><rect width="30" height="12" fill="#abc"/><text x="4">資料 &amp; 値</text></svg>'
markup_call("帳票SVG",svg,'<svg xmlns="http://www.w3.org/2000/svg"><rect width="30" height="12" fill="#abc"></rect><text x="4">資料 &amp; 値</text></svg>')
for fragment in ['<image href="test.png"/>','<rect style="fill:red"/>','<rect fill="url(#paint)"/>',
                 '<a href="#link"/>','<path d="M 1e999 0"/>','<foreignObject/>']:
    markup_call("report_svg",'<svg xmlns="http://www.w3.org/2000/svg">'+fragment+'</svg>',"null")
print("PASS safe report markup")
