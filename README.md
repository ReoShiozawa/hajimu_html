# hajimu_html

## v0.2.0 の新機能

[表の見出し・レコード・列、定義一覧、テキスト列・属性列の抽出](examples/workflow.jp) を追加しました。
結合セルの展開、ページのメタ情報、リソースやフォームの初期値の取得にも対応します。

新機能はこのディレクトリで `make` を実行し、`取り込む "./hajimu_html.hjp" として P` で試せます。

## 公式パッケージの導入

v0.2.0 の対象は macOS arm64、Linux x64（Ubuntu 24.04）、Windows x64（MSYS2 UCRT64）です。はじむ v1.6.0 を使用します。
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
| 表データ / table_rows | (table要素) → 結合を展開した二次元配列。各セルは整形した文字列、欠けた位置は null |
| 表セル / table_cells | (table要素) → 同じ配置の要素ハンドルの二次元配列。結合範囲内では同じハンドルを返す |
| 表見出し / table_headers | (table要素) → 結合を展開し、重複を区別した列名の配列 |
| 表レコード / table_records | (table要素) → 各行を [[列名,値],...] とした配列。値は整形文字列、欠けたセルは null |
| 表列 / table_column | (table要素,列名) → 指定列の値を行順に取得。未知の列名は null |
| テキスト列 / select_texts | (d,CSS) → 一致要素ごとの整形テキストの配列 |
| 属性列 / select_attrs | (d,CSS,属性名) → 一致要素ごとの属性値の配列。属性がなければその位置は null |
| 定義一覧 / definitions | (dl要素) → [[用語配列,説明配列],...]。同じまとまりの複数の用語や説明を保持 |
| リンク一覧 / links | (e,基準URL) → 自身と子孫の a 要素から [[表示文,絶対URL],...] を文書順に抽出 |
| 基準URL / base_url | (d,ページURL) → head の最初の base[href] を解決したURL |
| メタ情報 / metadata | (d) → [[キー,値],...]。html の lang、head の title と meta。重複を保持 |
| ページリンク / page_links | (d,ページURL) → 文書の基準URLで解決した [[表示文,絶対URL],...] |
| リソース一覧 / resources | (d,ページURL) → [[タグ,属性,絶対URL,補足],...] |
| フォーム送信先 / form_target | (form要素,ページURL) → [メソッド,絶対URL,符号化形式] |
| フォーム項目 / form_fields | (form要素) → [[名前,値],...]。同名の値も文書順に保持 |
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

## 表から資料のリンクを取り出す

文字列の集計には表データ、セルの属性や子要素を調べるには表セルを使います。
次の例では「東」が2行に展開されるので、2行目も資料の列番号は1です。

```jp
取り込む "hajimu_html" として P
変数 source = "<table><tr><th rowspan='2'>東</th><td>速報</td></tr>"
source = source + "<tr><td><a href='../data.csv'>確報</a></td></tr></table>"
変数 doc = P["解析"](source)
変数 t = P["先頭"](doc,"table")
変数 rows = P["表データ"](t)
変数 cells = P["表セル"](t)
表示(rows)
表示(P["リンク一覧"](cells[1][1],"https://example.org/news/index.html"))
P["閉じる"](doc)
```

結果は `[[東, 速報], [東, 確報]]` と `[[確報, https://example.org/data.csv]]` です。
文書を閉じるとセルのハンドルは無効になります。抽出済みの文字列はそのまま使えます。

- 表は DOM 順です。table 直下と thead、tbody、tfoot 直下の tr を行とし、
  各行直下の th、td を並べます。行や列は表示状態で削除せず、セルの本文は
  整形テキストと同様に処理し、入れ子の表を除きます。空セルは空文字です。
  最長行に足りない位置は null、行がない表は空配列になります。
- colspan は1〜1000、rowspan は0〜65534の整数です。rowspan の0はその行グループの
  最後まで、グループを越える値は末尾で切ります。属性省略時は1です。
  結合の重複、不正な値、展開後の縦横の積が10万を超える場合は null です。
  表データは結合による繰り返しを含め本文合計16 MiBまでです。
- リンク一覧にはページの最終URLなど、ユーザー情報なしのHTTP(S)基準URLを
  指定します（符号化後8192バイトまで）。base タグは自動適用しません。
  空白と日本語はパーセント符号化し、libxml2で相対参照を解決します。
  整形テキストの除外部分、空の href、解決できない参照、HTTP(S)以外、
  ユーザー情報のあるURLは省きます。重複は残し、該当なしは空配列です。
  上限は10万件、表示文とURLの合計16 MiB。通信やリンク先の安全性の判定は行いません。

## 列名を使ったデータ抽出

[実用例：観測表・地点一覧・単位をまとめて読む](examples/workflow.jp) は
`make` 後に `../../../jp/nihongo examples/workflow.jp` で実行できます。
例の表では `P["表見出し"](t)` が `[地点, 気温 / 最高, 気温 / 最低]`、
`P["表列"](t,"気温 / 最低")` が `[18, null]` になります。数値も文字列で返ります。

- thead の全行を見出しとして、上から ` / ` で結びます。同じ rowspan のセルは
  一度だけ使います。thead がないときは、先頭から th のみで構成された行を使います。
  scope が row または rowgroup の th を含む行は自動判定ではデータ行です。
  td のみの先頭行は見出しにせず保持します。tfoot は見出し・レコード・列の対象外です。
- 空の列名は左からの位置に応じて `列1`、`列2` などにし、同名の列は
  `#2`、`#3` と未使用の番号を付けます。列名は表見出しの出力と完全一致させます。
  列名と各出力はそれぞれ16 MiBまでで、表レコードでは各行の列名も合算します。
- テキスト列と属性列は検索と同じ文書順で、該当なしは `[]` です。
  同じCSSで両方を取得すれば同じ位置の要素を対応付けられます。
  属性なしの null と、値のない属性の空文字を区別します。
- 定義一覧は dl 直下、または直下の div 内の連続する dt と、それに続く dd を
  ひとまとまりにします。入れ子の dl は本文から除き、用語か説明が欠けると null です。
  dt と dd は計10万件まで。定義一覧とCSSによる各列も出力文字列の合計は16 MiBまでです。

## ページとフォームの抽出

[応用例：教材ページから資料と検索条件を取り出す](examples/advanced.jp) は
`make` の後に `../../../jp/nihongo examples/advanced.jp` で実行できます。
HTML文字列を内蔵しており、外部との通信はありません。例の検索条件は
`[[q, 光], [grade, 2], [pdf, on]]` です。項目配列は hajimu_http の
`フォーム` や `クエリ追加` に渡せます。送信先と項目の内容は使用前に確認してください。

- ページURLには取得後の最終URLを指定します。ユーザー情報なしのHTTP(S)で、
  符号化後8192バイトまでです。head 直下の先頭の base[href] がない、無効、または
  長すぎる場合はページURLを使います。従来の `links` は指定した基準URLをそのまま使います。
- メタ情報は lang の後に head 直下の要素を順に読みます。title は空白を整理し、
  meta は charset、または name・property・http-equiv の順で最初の空でない名前と
  content を取得します。キーの英字は小文字にし、og:image などの値はURL解決しません。
- リソースは link の href、object の data、img・画像入力・script・iframe・embed・
  audio・video・track・source の src、video の poster が対象です。補足は link の rel、
  画像の alt、それ以外は type（なければ空文字）です。非表示の部分木や非HTTP(S)参照は
  除きます。srcset、CSS、JavaScriptによる追加分は解析しません。
- フォーム送信先はGETまたはPOSTのみです。action が空ならページ自身、相対指定なら
  文書の基準URLから解決し、フラグメントは除きます。既定はGETと
  `application/x-www-form-urlencoded` です。ボタンによる上書きは反映しません。
- フォーム項目はHTML上の初期値を読みます。form 属性で関連付けた外部項目、hidden、
  textarea、選択済みの複数の option に対応します。単一選択で指定なし・表示行数1なら
  最初の有効な選択肢を使います。チェック済みで value なしの項目は `on` です。
  同名のラジオボタンに checked が複数あれば、文書順で最後のものを優先します。
  無名・無効・未チェックの項目、パスワード、ファイル、送信ボタン類は除きます。
  disabled の fieldset は最初の legend 内だけを対象にします。hidden にも機密情報が
  含まれる場合があります。ブラウザの入力検証や型ごとの値の補正、送信は行いません。
- 各一覧は最大10万件・文字列合計16 MiBです。該当なしは空配列、無効なハンドルや
  上限超過は null です。URLの解決結果が安全な接続先であることは保証しません。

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
解析・抽出APIはJavaScriptの実行、描画、汎用サニタイズ、CSSの動的状態・疑似要素・名前空間・
完全なエスケープ構文には対応しません。外部リソース取得は行いません。

## 帳票向けの限定マークアップ

HTMLを解析・抽出するだけでは、入力されたマークアップを表示しても安全とは限りません。帳票で使える狭い範囲だけを再生成する以下のAPIを提供します。

| API | 契約 |
|---|---|
| HTMLエスケープ / escape_html(text) | HTMLの本文・引用符付き属性用に `& < > " '` を変換。JavaScript、CSS、URL用のエンコードではない |
| 帳票HTML / report_html(markup) | テキスト、段落、見出し、強調、リスト、表などを新規構築。属性は全除去。未知の要素は子ごと除去。リンク/画像/フォーム/SVG/スクリプト等は対象外 |
| 帳票SVG / report_svg(markup) | SVG名前空間の限定図形と文字だけを新規構築。未対応ノード・属性・値があれば文書全体をnullで拒否 |

SVGはsvg/g/line/rect/circle/ellipse/polyline/polygon/path/text/title/descのみ。座標・寸法等は絶対値100万以下の数値、色は#RGB/#RRGGBB/none/black/whiteに限定。パスの長さ・数値個数にも上限を設けています。外部参照、イベント、style、DTD、名前空間付き属性、foreignObject、アニメーション等は受け付けません。入力は1MiB以内、出力は6MiBまで。完全なブラウザ用汎用サニタイザー、CSSや描画結果・精度の検証ではなく、限定書式の帳票向けです。帳票ページの本文には別途適切なCSPを設定し、既存の解析結果をそのままinnerHTMLへ挿入しないでください。

```jp
取り込む "hajimu_html" として H
表示(H["HTMLエスケープ"]("測定値 < 10"))
表示(H["帳票HTML"]("<p>測定値<strong>9.5</strong></p>"))
表示(H["帳票SVG"]("<svg xmlns='http://www.w3.org/2000/svg'><rect width='50' height='12' fill='#abc'/></svg>"))
```

### 不正な書式を文書ごと拒否し、文字をそのまま表示する場合

| 日本語 / English | 動作 |
|---|---|
| 帳票文字 / escape_report_text(原文) | 文字データだけを安全にエスケープ。XML 1.0で使えない制御文字・不正UTF-8は拒否 |
| 厳密帳票HTML / report_html_strict(断片) | 許可タグだけの厳密なXML風HTML断片。未知タグ・属性・名前空間・DTD・PIや構文不正があれば全体をnull |
| 帳票表 / report_table(見出し配列, 行配列) | 行幅を検査し、各セルを文字データとして扱う安全な固定HTML表を作成 |

帳票文字は元の表示文字を復元できるよう、CRを `&#13;` にします。改行・日本語・
絵文字・結合文字・引用符・空白を含むセルもマークアップとして解釈しません。
表の見出しと値は文字列（セルのみnullは空文字扱い）、最大128列・4096行・50000セル、
入力文字列合計1MiB・出力6MiB。未知の型・行幅超過は部分結果を返しません。

厳密帳票HTMLはHTMLのエラー回復を利用せずXML断片として解析して再構築します。
`<br/>`・`<hr/>` のようなXML表記、名前付き実体はXML既定のもののみ。
属性・未知タグは無害そうでも拒否します。従来の `report_html`（未知部分を除去）も維持します。
XMLの通常の改行正規化やHTML DOMの入れ子修復は残り得るため、単なる原文データの表示には
`report_table`・`escape_report_text` を使用してください。
一般的なHTMLサニタイザー・SVG描画精度の保証ではありません。
帳票SVGのテキスト再出力もCRの文字参照を維持します。
帳票は適切なCSPを持つ固定のローカルページに表示してください。

`make test-strict-report HAJIMU=...` は標準の原文・構造拒否試験。さらに
`HAJIMU_BROWSER` と `CHROMEDRIVER` を指定すると、実ローカルChromeの固定CSPで
HTML表・厳密HTML・SVGそれぞれのDOM本文が完全一致するか確認できます。
