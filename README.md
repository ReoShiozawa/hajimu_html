# hajimu_html

## 公式パッケージの導入

v0.1.1 の対象は macOS arm64、Linux x64（Ubuntu 24.04）、Windows x64（MSYS2 UCRT64）です。はじむ v1.6.0 を使用します。
新しいプロジェクトでは最初に `nihongo pkg init` を実行します。

```sh
nihongo pkg add hajimu_html
```

はじむからは `取り込む "hajimu_html" として P` で使用できます。
以下のビルド手順はソースから開発する場合のものです。

## ソースビルドの依存関係

HTML解析・CSS要素検索は C++17、make、libxml2 を使用します。実行時は Python 不要です。

- macOS: Xcode Command Line Tools のコンパイラとSDKの libxml2。
- Ubuntu 24.04 x64: `g++ make pkg-config libxml2-dev`。実行時は `libxml2`、試験は `python3`。
- Windows x64: MSYS2 UCRT64 シェルで `make`、`mingw-w64-ucrt-x86_64-gcc`、
  `mingw-w64-ucrt-x86_64-pkgconf`、`mingw-w64-ucrt-x86_64-libxml2`。
  試験には `mingw-w64-ucrt-x86_64-python` を使います。

Linux と UCRT64 は `pkg-config libxml-2.0` を使用します。Windows では
libxml2 とその依存DLLを読み込めるように、UCRT64 の bin を PATH に含めます。
試験例: `make test PYTHON=python3 HAJIMU=C:/tools/hajimu.exe`。
Python は UCRT64 のネイティブ版（`os.name == "nt"`）を使用します。
解析対象はファイル名ではなくUTF-8のHTML文字列です。属性値はOSのパスに変換しません。

```sh
make
make test HAJIMU=../../../jp/nihongo
../../../jp/nihongo examples/quickstart.jp
```

```jp
取り込む "hajimu_html" として P
変数 doc = P["解析"]("<main><a href='/docs'>はじむ</a></main>")
変数 link = P["先頭"](doc,"main > a[href]")
表示(P["テキスト"](link))
表示(P["属性"](link,"href"))
P["閉じる"](doc)
```

## API

日英どちらの名前でも同じ関数です。d は文書、e は要素のハンドル。
同じ要素の識別子は文書を閉じるまで同一です。数値を直接指定せず、返り値を使用してください。
失敗は null。直後の エラー / last_error() は説明文字列、エラー情報 / error_info() は
配列を返します。正常な未一致では説明は空文字。次の通常呼出でエラーは消えます。

| 日本語 / English | 引数と動作 |
|---|---|
| 解析 / parse | (HTML文字列) → d。UTF-8、NULなし、16 MiB以内 |
| 制限付き解析 / parse_limited | (HTML文字列,最大バイト数,最大要素数,最大深さ) → d。上限超過は部分文書を返さず null |
| 閉じる / close | (d) → 真。文書と全要素を一括解放 |
| ルート / root | (d) → 文書のルート要素 |
| 検索 / select、先頭 / first | (d,CSS) ルートを含む文書から全件配列または最初の要素 |
| 子孫検索 / find、子孫先頭 / find_first | (e,CSS) 自身を除く子孫から全件配列または最初の要素 |
| 一致 / matches | (e,CSS) → 真偽値 |
| 属性 / attr | (e,名前) → 復号済み文字列。属性なしは null |
| 属性一覧 / attributes | (e) → [[名前,値],...] |
| テキスト / text | (e) → 子孫を含むテキスト。空白を保持、script等も対象 |
| 整形テキスト / clean_text | (e) → script、style、template、noscript、hidden属性のある部分木を省き、HTML空白・改行・主なブロック境界を空白1個に整理 |
| タグ / tag | (e) → タグ名 |
| 子要素 / children | (e) → 直接の子要素配列 |
| 親 / parent、前 / previous、次 / next | (e) → 親要素、直前・直後の兄弟要素。テキストやコメントは数えない |
| 内部HTML / inner_html、外部HTML / outer_html | (e) → 内側または自身を含むHTMLの再出力 |
| URL解決 / resolve_url | (基準URL,相対参照) → libxml2で結合したURI。通信・安全性の判定は行わない |

検索結果は文書順で重複なし。該当なしは全件なら []、単一なら null。
文書の解析で html/body 等が補われたり、再出力時に省略可能な終了タグや
引用符・実体参照が変化したりします。

## 解析上限と抽出

通常の解析上限は16 MiB、25万要素、深さ256です。制限付き解析では各上限を
1以上の整数で引き下げられます。属性は1要素1024件、文書全体25万件までです。
要素数と深さはlibxml2が補ったhtml・body等を含み、ルートは深さ1です。
libxml2自体の制限も適用されます。バイト数は文字数ではなくUTF-8で数えます。

例: `P["parse_limited"](source,1048576,20000,64)` で解析し、取得した要素に
`P["clean_text"](elem)` を使います。整形は部分木の構造に基づく簡易処理で、
CSSによる表示状態は判定せず、pre内の空白もまとめます。原文に近い空白が必要な場合は
従来の `text` を使用してください。

## CSS対応範囲

- タグ、*、#id、.class、カンマ区切り、子孫、子 >、隣接 +、後続兄弟 ~。
- 属性の存在、=、~=、|=、^=、$=、*= と i（ASCII大小無視）・s。
- :root、:scope、:empty、:first-child、:last-child、:only-child、
  :nth-child(2n+1)、:nth-last-child(odd) と各 -of-type 版。
- :not、:is、:where と :has（子孫・直接の子から開始、入れ子不可）。
  例: `article:has(> h2) a[href]:not(.disabled)`。
  子孫検索で基準要素の直接の子を取る場合は `:scope > li`。
- CSSは4096バイト以内、結果は10万件以内。入れ子・結合子・探索量にも
  上限があります。位置検索は同じ兄弟の番号を検索中に再利用します。
  `:nth-child(2n + 1)` は有効ですが、数値の途中などの空白は構文エラーです。

ブラウザのHTML5構文解析とは異なり、壊れたHTMLの復元はlibxml2依存です。
JavaScriptの実行、描画、サニタイズ、CSSの動的状態・疑似要素・名前空間・
完全なエスケープ構文には対応しません。外部リソース取得は行いません。
