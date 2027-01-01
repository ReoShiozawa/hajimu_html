"""Native strict report tests; optional real local Chrome through hajimu_browser."""
import html.parser
import http.server
import json
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
import time

root=pathlib.Path(__file__).resolve().parents[1]
runtime=pathlib.Path(sys.argv[1]).resolve()
literal="  日本語 <script/> & \"引用\" '記号' e\u0301 😀\r\n次の行  "
args=lambda s:json.dumps(s,ensure_ascii=False)
with tempfile.TemporaryDirectory() as td:
    folder=pathlib.Path(td)
    invalid=folder/"invalid.bin"
    invalid.write_bytes(bytes([0xC0,0x80]))
    src=folder/"test.jp"
    src.write_text(f'''import "{root/"hajimu_html.hjp"}" as H
var 原文={args(literal)}
var escape=H.escape_report_text(原文)
assert(escape!=null,"literal")
var strict=H.report_html_strict("<p>"+escape+"</p><br/>")
var table=H.report_table(["名称","値"],[[原文,"  0  "],["空",null]])
var svg=H.report_svg("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 600 100'><text x='2' y='20'>"+escape+"</text></svg>")
assert(strict!=null and table!=null and svg!=null,"safe outputs")
表示(json_encode([escape,strict,table,svg]))
assert(is_null(H.report_html_strict("<script/>")),"unknown element")
assert(is_null(H.report_html_strict("<p class='x'>plain</p>")),"attribute")
assert(is_null(H.report_html_strict("<img src='/forbidden'/>")),"external reference element")
assert(is_null(H.report_html_strict("<p><strong>broken</p>")),"malformed")
assert(is_null(H.report_html_strict("<!DOCTYPE x><p/>")),"DTD")
assert(is_null(H.report_html_strict("<?x y?><p/>")),"PI")
assert(is_null(H.report_html_strict("<br><p/></br>")),"void content")
assert(is_null(H.report_html_strict("<p xmlns='urn:unknown'>x</p>")),"namespace")
assert(is_null(H.report_svg("<svg xmlns='http://www.w3.org/2000/svg'><image href='/forbidden'/></svg>")),"SVG external")
assert(is_null(H.report_svg("<svg xmlns='http://www.w3.org/2000/svg'><foreignObject/></svg>")),"SVG unknown")
assert(is_null(H.report_svg("<svg xmlns='http://www.w3.org/2000/svg'><rect style='x'/></svg>")),"SVG style")
assert(is_null(H.report_table(["a","b"],[["one"]])),"shape")
assert(is_null(H.report_table(["a"],[[123]])),"literal strings only")
assert(is_null(H.escape_report_text(読み込む("{invalid}"))),"invalid UTF-8")
''',encoding="utf-8")
    result=subprocess.run([str(runtime),str(src)],cwd=folder,capture_output=True,text=True,check=True,timeout=20)
    escaped,strict,table,svg=json.loads(result.stdout.strip())
    assert "&#13;" in escaped and "&lt;script/&gt;" in escaped
    assert "&#13;" in svg and "&#13;" in table
    # Validate native reconstruction without instantiating a page that contains
    # an active disallowed node.
    class Text(html.parser.HTMLParser):
        def __init__(self):
            super().__init__(convert_charrefs=True)
            self.items=[]
        def handle_data(self,data):self.items.append(data)
    text=Text();text.feed(strict)
    assert "".join(text.items)==literal
    print("PASS strict HTML/XML subset, attribute/unknown/DTD/ref rejection, literal table escaping, SVG text and exact CR/Unicode")
    if len(sys.argv)==2:
        sys.exit(0)

    plugin,driver=(pathlib.Path(v).resolve() for v in sys.argv[2:4])
    page=('<!doctype html><meta charset="utf-8"><section id="strict">'+strict+
          '</section><section id="table">'+table+'</section><section id="diagram">'+svg+'</section>').encode("utf-8")
    class Site(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            self.server.paths.append(self.path)
            self.send_response(200 if self.path=="/" else 404)
            self.send_header("Content-Type","text/html; charset=utf-8")
            self.send_header("Content-Security-Policy","default-src 'none'; object-src 'none'; base-uri 'none'; form-action 'none'")
            self.end_headers()
            if self.path=="/":self.wfile.write(page)
        def log_message(self,*args):pass
    with http.server.ThreadingHTTPServer(("127.0.0.1",0),Site) as site:
        site.paths=[]
        threading.Thread(target=site.serve_forever,daemon=True).start()
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0));port=sock.getsockname()[1]
        server=subprocess.Popen([str(driver),f"--port={port}","--allowed-ips=127.0.0.1"],
            env=dict(os.environ,TMPDIR=td,TEMP=td,TMP=td),stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
        try:
            end=time.monotonic()+8
            while time.monotonic()<end:
                if server.poll() is not None:raise RuntimeError(server.stderr.read())
                try:
                    with socket.create_connection(("127.0.0.1",port),timeout=.2):break
                except OSError:time.sleep(.05)
            else:raise TimeoutError("ChromeDriver")
            src.write_text(f'''import "{plugin}" as B
var s=B.start_fixture_headless({port})
assert(s!=null,"fixture")
assert(B.navigate(s,"http://127.0.0.1:{site.server_port}/"),"loopback")
assert(B.literal_text(s,"#strict p")=={args(literal)},"strict DOM text")
assert(B.literal_text(s,"#table tbody tr td")=={args(literal)},"table DOM text")
assert(B.literal_text(s,"#diagram svg text")=={args(literal)},"SVG DOM text")
assert(B.count(s,"script,iframe,object,image,foreignObject")==0,"no forbidden DOM nodes")
assert(B.quit(s),"quit")
表示("DOM exact")
''',encoding="utf-8")
            result=subprocess.run([str(runtime),str(src)],cwd=folder,capture_output=True,text=True,check=True,timeout=60)
            assert result.stdout.strip()=="DOM exact",(result.stdout,result.stderr)
            assert all(p in ("/","/favicon.ico") for p in site.paths),site.paths
            print("PASS isolated real Chrome fixed CSP: exact strict HTML, table and SVG textContent; no forbidden DOM or request")
        finally:
            server.terminate();server.wait(timeout=10)
            site.shutdown()
