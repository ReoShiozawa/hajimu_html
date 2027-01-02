#include "common.hpp"
#include <libxml/HTMLparser.h>
#include <libxml/HTMLtree.h>
#include <libxml/parser.h>
#include <libxml/xmlmemory.h>
#include <libxml/xmlstring.h>
#include <libxml/uri.h>
#include <functional>
#include <optional>
#include <charconv>
#include <tuple>

using Node = xmlNodePtr;
static string lower(string s){
    for(char& c:s) if(c>='A' && c<='Z') c+='a'-'A';
    return s;
}
static string take(xmlChar* p){
    unique_ptr<xmlChar,xmlFreeFunc> guard(p,xmlFree);
    return p ? (const char*)p : "";
}
static string tag(Node n){return (const char*)n->name;}
static string prop(Node n,const string& name){return take(xmlGetProp(n,BAD_CAST name.c_str()));}
static bool has(Node n,const string& name){return xmlHasProp(n,BAD_CAST name.c_str());}
static Node parent(Node n){
    return n->parent && n->parent->type==XML_ELEMENT_NODE ? n->parent : nullptr;
}
static bool space(char c){return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\f';}
static bool token(const string& s,const string& t){
    if(t.empty()) return false;
    for(size_t i=0;i<s.size();){
        if(space(s[i])){++i;continue;}
        size_t j=i;
        while(i<s.size()&&!space(s[i])) ++i;
        if(!s.compare(j,i-j,t)) return true;
    }
    return false;
}
#include "selector.hpp"

struct Document {
    unique_ptr<xmlDoc,decltype(&xmlFreeDoc)> doc;
    map<Node,int> ids;
    explicit Document(xmlDocPtr p):doc(p,xmlFreeDoc){}
};
// Keep document and element handles disjoint even when they are passed to the wrong API.
static Handles<unique_ptr<Document>> docs{{},1000000000};
static map<int,pair<Document*,Node>> nodes;
static int nextNode=0;
static Value handle(Document* d,Node n){
    if(!n) return hajimu_null();
    auto& id=d->ids[n];
    if(!id){
        check(nextNode<1000000000,"要素上限");
        id=++nextNode;
        nodes.emplace(id,make_pair(d,n));
    }
    return hajimu_number(id);
}
static auto lookup(const Value& v){
    auto it=nodes.find(integer(v));
    check(it!=nodes.end(),"無効な要素です");
    return it->second;
}
static Node node(Args a){return lookup(a[0]).second;}
// Intercept the per-context DOM builder before it allocates each element.
// The C callbacks never throw or modify libxml's global handlers.
struct ParseBudget {
    int remaining,maxDepth,depth=0,attributes=0;
    const char* failure=nullptr;
    startElementSAXFunc start=nullptr;
    endElementSAXFunc end=nullptr;
    static void open(void* data,const xmlChar* name,const xmlChar** attrs) noexcept {
        auto ctx=static_cast<htmlParserCtxtPtr>(data);
        auto& b=*static_cast<ParseBudget*>(ctx->_private);
        if(b.failure) return;
        if(--b.remaining<0) b.failure="HTML要素数上限";
        else if(++b.depth>b.maxDepth) b.failure="HTML階層上限";
        for(int i=0;attrs&&attrs[i]&&!b.failure;i+=2)
            if(i>=2048||++b.attributes>250000) b.failure="HTML属性数上限";
        if(b.failure){xmlStopParser(ctx);return;}
        b.start(data,name,attrs);
    }
    static void close(void* data,const xmlChar* name) noexcept {
        auto ctx=static_cast<htmlParserCtxtPtr>(data);
        auto& b=*static_cast<ParseBudget*>(ctx->_private);
        if(b.failure) return;
        if(b.depth>0) --b.depth;
        b.end(data,name);
    }
};
static Value parse(int argc,Args a){
    constexpr int maxBytes=16*1024*1024,maxElements=250000,maxDepth=256;
    int bytes=argc==4?integer(a[1],1,maxBytes):maxBytes;
    int elements=argc==4?integer(a[2],1,maxElements):maxElements;
    ParseBudget budget{elements,argc==4?integer(a[3],1,maxDepth):maxDepth};
    check(a[0].type==VALUE_STRING&&a[0].string.byte_length>0&&a[0].string.byte_length<=bytes,
          "HTML入力サイズ範囲外です");
    auto s=str(a[0]);
    check(xmlCheckUTF8(BAD_CAST s.c_str()),"UTF-8 HTMLが必要です");
    unique_ptr<htmlParserCtxt,decltype(&htmlFreeParserCtxt)> ctx(htmlNewParserCtxt(),htmlFreeParserCtxt);
    check(ctx&&ctx->sax&&ctx->sax->startElement&&ctx->sax->endElement&&ctx->userData==ctx.get(),
          "HTML解析初期化失敗");
    ctx->_private=&budget;
    budget.start=ctx->sax->startElement;
    budget.end=ctx->sax->endElement;
    ctx->sax->startElement=ParseBudget::open;
    ctx->sax->endElement=ParseBudget::close;
    auto d=make_unique<Document>(nullptr);
    d->doc.reset(htmlCtxtReadMemory(ctx.get(),s.data(),int(s.size()),nullptr,"UTF-8",
        HTML_PARSE_NONET|HTML_PARSE_RECOVER|HTML_PARSE_NOERROR|HTML_PARSE_NOWARNING|HTML_PARSE_NODEFDTD));
    if(budget.failure) throw runtime_error(budget.failure);
    check(budget.remaining<elements,"HTML要素がありません");
    check(d->doc && xmlDocGetRootElement(d->doc.get()),"HTML解析失敗");
    return docs.add(std::move(d));
}
static Value release(int,Args a){
    for(auto& p:docs.get(a[0])->ids) nodes.erase(p.second);
    return docs.close(a[0]);
}
static Value root(int,Args a){
    auto d=docs.get(a[0]).get();
    return handle(d,xmlDocGetRootElement(d->doc.get()));
}
static vector<Node> matching(Node start,const string& css,bool scoped=false,bool first=false){
    Selector sel(css,start);
    vector<Node> hits;
    for(Node n=scoped?xmlFirstElementChild(start):start;n;){
        if(sel.matches(n)){
            if(first) return {n};
            check(hits.size()<100000,"一致件数上限");
            hits.push_back(n);
        }
        if(auto child=xmlFirstElementChild(n)){n=child;continue;}
        while(n!=start&&!xmlNextElementSibling(n)) n=parent(n);
        n=n==start?nullptr:xmlNextElementSibling(n);
    }
    return hits;
}
template<bool scoped,bool first> static Value query(int,Args a){
    Document* d;
    Node start;
    if(scoped) tie(d,start)=lookup(a[0]);
    else {
        d=docs.get(a[0]).get();
        start=xmlDocGetRootElement(d->doc.get());
    }
    auto hits=matching(start,str(a[1]),scoped,first);
    if(first) return hits.empty()?hajimu_null():handle(d,hits.front());
    auto result=hajimu_array();
    for(auto n:hits) hajimu_array_push(&result,handle(d,n));
    return result;
}
static Value match(int,Args a){return hajimu_bool(Selector(str(a[1]),node(a)).matches(node(a)));}
static Value attr(int,Args a){
    auto n=node(a);
    auto k=lower(str(a[1]));
    return has(n,k)?textValue(prop(n,k)):hajimu_null();
}
static Value attrs(int,Args a){
    auto n=node(a);
    auto result=hajimu_array();
    for(auto p=n->properties;p;p=p->next){
        auto row=hajimu_array();
        string k=(const char*)p->name;
        hajimu_array_push(&row,textValue(k));
        hajimu_array_push(&row,textValue(prop(n,k)));
        hajimu_array_push(&result,row);
    }
    return result;
}
static Value contents(int,Args a){return textValue(take(xmlNodeGetContent(node(a))));}
static bool omitted(Node n){
    auto k=tag(n);
    return k=="script"||k=="style"||k=="template"||k=="noscript"||has(n,"hidden");
}
static string normalizedText(Node start,const char* skipTag=nullptr){
    string out;
    bool gap=false;
    auto block=[](Node n){
        if(n->type!=XML_ELEMENT_NODE) return false;
        static const string names=" address article aside blockquote br caption dd div dl dt fieldset figcaption figure footer form h1 h2 h3 h4 h5 h6 header hr li main nav ol p pre section table td th tr ul ";
        return names.find(" "+tag(n)+" ")!=string::npos;
    };
    for(Node n=start;n;){
        bool skip=false;
        if(n->type==XML_ELEMENT_NODE){
            bool nested=skipTag&&tag(n)==skipTag;
            skip=omitted(n)||nested;
            if(nested) gap=true;
            if(!skip&&block(n)) gap=true;
        }else if((n->type==XML_TEXT_NODE||n->type==XML_CDATA_SECTION_NODE)&&n->content){
            for(auto p=n->content;*p;++p){
                if(space(*p)){gap=true;continue;}
                if(gap&&!out.empty()) out+=' ';
                gap=false;
                out+=char(*p);
            }
        }
        if(!skip&&n->children){n=n->children;continue;}
        while(n!=start&&!n->next){
            n=n->parent;
            if(block(n)) gap=true;
        }
        n=n==start?nullptr:n->next;
    }
    return out;
}
static Value cleanText(int,Args a){return textValue(normalizedText(node(a)));}

static size_t cellSpan(Node cell,bool vertical){
    auto key=vertical?"rowspan":"colspan";
    if(!has(cell,key)) return 1;
    auto s=prop(cell,key);
    auto first=s.find_first_not_of(" \t\r\n\f"),last=s.find_last_not_of(" \t\r\n\f");
    check(first!=string::npos,"空の結合数です");
    size_t count=0;
    auto end=s.data()+last+1;
    auto parsed=from_chars(s.data()+first,end,count);
    check(parsed.ec==errc()&&parsed.ptr==end&&
          (vertical?count<=65534:count>=1&&count<=1000),"セル結合数が不正です");
    return count;
}
using Grid=vector<vector<Node>>;
static Grid tableGrid(Node table,vector<Node>* rowNodes=nullptr){
    check(tag(table)=="table","table要素が必要です");
    // 直下の行と各行グループだけを拾い、入れ子の表は混ぜない。
    vector<Node> rows;
    vector<size_t> ends;
    for(Node child=xmlFirstElementChild(table);child;child=xmlNextElementSibling(child)){
        auto k=tag(child);
        if(k=="tr") rows.push_back(child);
        else if(k=="thead"||k=="tbody"||k=="tfoot"){
            ends.push_back(rows.size());
            // 見出し付き抽出では、脚注専用の列を表の幅に含めない。
            if(rowNodes&&k=="tfoot") continue;
            for(Node r=xmlFirstElementChild(child);r;r=xmlNextElementSibling(r))
                if(tag(r)=="tr") rows.push_back(r);
            ends.push_back(rows.size());
        }
    }
    if(rows.empty()) return {};
    ends.push_back(rows.size());
    constexpr size_t maxSlots=100000;
    check(rows.size()<=maxSlots,"表の行数上限");
    // 空白の補完も含む長方形全体で上限を判定する。
    const size_t maxWidth=maxSlots/rows.size();
    Grid grid(rows.size());
    size_t width=0,y=0;
    for(auto end:ends) for(;y<end;++y){
        size_t x=0;
        for(Node cell=xmlFirstElementChild(rows[y]);cell;cell=xmlNextElementSibling(cell)){
            if(tag(cell)!="td"&&tag(cell)!="th") continue;
            while(x<grid[y].size()&&grid[y][x]) ++x;
            size_t right=x+cellSpan(cell,false);
            check(right<=maxWidth,"展開後の表が10万マスを超えます");
            auto height=cellSpan(cell,true);
            size_t bottom=height?min(end,y+height):end;
            for(size_t i=y;i<bottom;++i){
                if(grid[i].size()<right) grid[i].resize(right);
                for(size_t j=x;j<right;++j){
                    check(!grid[i][j],"結合セルが重複しています");
                    grid[i][j]=cell;
                }
            }
            width=max(width,right);
            x=right;
        }
    }
    for(auto& row:grid) row.resize(width);
    if(rowNodes) *rowNodes=std::move(rows);
    return grid;
}
template<bool asText> static Value extractTable(int,Args a){
    auto [d,n]=lookup(a[0]);
    auto grid=tableGrid(n);
    map<Node,string> texts;
    if(asText){
        // 同じセルは一度だけ整形し、返す文字列の合計は複製分も数える。
        size_t remaining=16*1024*1024;
        for(auto& row:grid) for(Node cell:row) if(cell){
            auto entry=texts.try_emplace(cell);
            auto& value=entry.first->second;
            if(entry.second) value=normalizedText(cell,"table");
            check(value.size()<=remaining,"展開後の表テキストが16 MiBを超えます");
            remaining-=value.size();
        }
    }
    auto out=hajimu_array();
    for(auto& row:grid){
        auto values=hajimu_array();
        for(Node cell:row)
            hajimu_array_push(&values,asText&&cell?textValue(texts.at(cell)):handle(d,cell));
        hajimu_array_push(&out,values);
    }
    return out;
}
static Value nameOf(int,Args a){return textValue(tag(node(a)));}
static Value children(int,Args a){
    auto [d,n]=lookup(a[0]);
    auto r=hajimu_array();
    for(Node c=xmlFirstElementChild(n);c;c=xmlNextElementSibling(c)) hajimu_array_push(&r,handle(d,c));
    return r;
}
template<Node(*step)(Node)> static Value relative(int,Args a){
    auto [d,n]=lookup(a[0]);
    return handle(d,step(n));
}
template<bool inner> static Value dump(int,Args a){
    auto n=node(a);
    unique_ptr<xmlBuffer,decltype(&xmlBufferFree)> buf(xmlBufferCreate(),xmlBufferFree);
    check(bool(buf),"バッファ不足");
    for(auto c=inner?n->children:n;c;c=inner?c->next:nullptr)
        check(htmlNodeDump(buf.get(),n->doc,c)>=0,"HTML出力失敗");
    auto data=xmlBufferContent(buf.get());
    return textValue(data?reinterpret_cast<const char*>(data):"");
}
static Value resolve(int,Args a){
    auto p=xmlBuildURI(BAD_CAST str(a[1]).c_str(),BAD_CAST str(a[0]).c_str());
    check(p,"URL解決失敗");
    return textValue(take(p));
}
static string linkUri(const string& s){
    auto first=s.find_first_not_of(" \t\r\n\f");
    if(first==string::npos) return "";
    auto last=s.find_last_not_of(" \t\r\n\f");
    // 既存の % エスケープや区切りを保ち、空白とUTF-8のバイトを符号化する。
    static constexpr char hex[]="0123456789ABCDEF";
    string out;
    for(size_t i=first;i<=last;++i){
        unsigned char c=s[i];
        if(c<32||c==127||c=='\\') return "";
        if(c==' '||c>=128){
            out+='%';out+=hex[c>>4];out+=hex[c&15];
        }else out+=char(c);
    }
    return out;
}
static bool webUri(const string& url){
    unique_ptr<xmlURI,decltype(&xmlFreeURI)> uri(xmlParseURI(url.c_str()),xmlFreeURI);
    if(!uri||!uri->scheme||!uri->server||!*uri->server||uri->user) return false;
    auto scheme=lower(uri->scheme);
    return scheme=="http"||scheme=="https";
}
static string pageUrl(const Value& url){
    auto base=linkUri(str(url));
    check(base.size()<=8192&&webUri(base),"有効なHTTP(S)基準URLが必要です");
    return base;
}
static string webLink(const string& base,const string& href){
    auto ref=linkUri(href);
    if(ref.empty()) return "";
    auto url=take(xmlBuildURI(BAD_CAST ref.c_str(),BAD_CAST base.c_str()));
    return webUri(url)?url:"";
}
static Node documentRoot(Args a){return xmlDocGetRootElement(docs.get(a[0])->doc.get());}
static Node headOf(Node root){
    for(Node n=xmlFirstElementChild(root);n;n=xmlNextElementSibling(n))
        if(tag(n)=="head") return n;
    return nullptr;
}
static string documentBase(Node root,const string& page){
    // 最初の base[href] だけを採用し、無効なら元のページに戻す。
    auto head=headOf(root);
    for(Node n=head?xmlFirstElementChild(head):nullptr;n;n=xmlNextElementSibling(n)){
        if(tag(n)!="base"||!has(n,"href")) continue;
        auto url=webLink(page,prop(n,"href"));
        if(!url.empty()&&url.size()<=8192) return url;
        break;
    }
    return page;
}
static Value baseUrl(int,Args a){
    return textValue(documentBase(documentRoot(a),pageUrl(a[1])));
}
static string trimmed(const string& s){
    auto first=s.find_first_not_of(" \t\r\n\f");
    return first==string::npos?"":s.substr(first,s.find_last_not_of(" \t\r\n\f")-first+1);
}
static Value strings(const vector<string>& values){
    auto result=hajimu_array();
    for(auto& v:values) hajimu_array_push(&result,textValue(v));
    return result;
}
struct TextRows {
    vector<vector<string>> rows;
    size_t remaining=16*1024*1024;
    void add(vector<string> row,const char* message="抽出件数または文字列サイズ上限"){
        check(rows.size()<100000,message);
        for(auto& v:row){
            check(v.size()<=remaining,message);
            remaining-=v.size();
        }
        rows.push_back(std::move(row));
    }
    Value result()const{
        auto out=hajimu_array();
        for(auto& row:rows) hajimu_array_push(&out,strings(row));
        return out;
    }
};
static void consumeText(size_t& remaining,size_t n){
    if(n>remaining) throw runtime_error("抽出文字列が16 MiBを超えます");
    remaining-=n;
}
template<bool attribute> static Value selectValues(int,Args a){
    auto root=documentRoot(a);
    string key;
    if(attribute){
        key=lower(str(a[2]));
        check(!key.empty()&&key.find_first_of(" \t\r\n\f/>=\"'<")==string::npos,
              "属性名が不正です");
    }
    vector<optional<string>> values;
    size_t remaining=16*1024*1024;
    for(Node n:matching(root,str(a[1]))){
        // 属性がない要素も位置を保ち、空文字と区別する。
        if(attribute&&!has(n,key)){values.emplace_back(nullopt);continue;}
        auto value=attribute?prop(n,key):normalizedText(n);
        consumeText(remaining,value.size());
        values.emplace_back(std::move(value));
    }
    auto out=hajimu_array();
    for(auto& value:values) hajimu_array_push(&out,value?textValue(*value):hajimu_null());
    return out;
}
struct TableView {
    Grid grid;
    vector<size_t> data;
    vector<string> names;
    map<Node,string> texts;
    const string& text(Node n){
        auto entry=texts.try_emplace(n);
        if(entry.second) entry.first->second=normalizedText(n,"table");
        return entry.first->second;
    }
    static bool heading(const vector<Node>& row){
        bool found=false;
        for(Node n:row) if(n){
            if(tag(n)!="th") return false;
            auto scope=lower(trimmed(prop(n,"scope")));
            if(scope=="row"||scope=="rowgroup") return false;
            found=true;
        }
        return found;
    }
    explicit TableView(Node table){
        vector<Node> rows;
        grid=tableGrid(table,&rows);
        if(grid.empty()) return;
        vector<size_t> headers;
        bool explicitHead=any_of(rows.begin(),rows.end(),[](Node n){return tag(parent(n))=="thead";});
        for(size_t i=0;i<rows.size();++i){
            auto group=tag(parent(rows[i]));
            if(group=="thead"||(!explicitHead&&data.empty()&&heading(grid[i]))) headers.push_back(i);
            else data.push_back(i);
        }
        // 同じ rowspan は一度だけ使い、上段から順に列名を組み立てる。
        size_t remaining=16*1024*1024;
        map<string,int> used;
        for(size_t x=0;x<grid.front().size();++x){
            string label;
            Node previous=nullptr;
            for(size_t y:headers){
                auto n=grid[y][x];
                if(!n||n==previous) continue;
                previous=n;
                auto& part=text(n);
                if(part.empty()) continue;
                consumeText(remaining,part.size()+(label.empty()?0:3));
                if(!label.empty()) label+=" / ";
                label+=part;
            }
            if(label.empty()){
                label="列"+to_string(x+1);
                consumeText(remaining,label.size());
            }
            auto entry=used.emplace(label,1);
            if(!entry.second){
                string suffix;
                do{suffix="#"+to_string(++entry.first->second);}while(!used.emplace(label+suffix,1).second);
                consumeText(remaining,suffix.size());
                label+=suffix;
            }
            names.push_back(std::move(label));
        }
    }
};
static Value tableHeaders(int,Args a){return strings(TableView(node(a)).names);}
template<bool column> static Value tableValues(int,Args a){
    TableView view(node(a));
    size_t first=0,last=view.names.size();
    if(column){
        auto it=find(view.names.begin(),view.names.end(),str(a[1]));
        check(it!=view.names.end(),"指定した列がありません");
        first=size_t(it-view.names.begin());
        last=first+1;
    }
    // 返却用配列の確保前に、繰り返す見出しも含めて検査する。
    size_t remaining=16*1024*1024;
    for(auto y:view.data) for(size_t x=first;x<last;++x){
        if(!column) consumeText(remaining,view.names[x].size());
        if(auto n=view.grid[y][x]) consumeText(remaining,view.text(n).size());
    }
    auto out=hajimu_array();
    for(auto y:view.data){
        if(column){
            auto n=view.grid[y][first];
            hajimu_array_push(&out,n?textValue(view.text(n)):hajimu_null());
            continue;
        }
        auto row=hajimu_array();
        for(size_t x=first;x<last;++x){
            auto pair=hajimu_array();
            auto n=view.grid[y][x];
            hajimu_array_push(&pair,textValue(view.names[x]));
            hajimu_array_push(&pair,n?textValue(view.text(n)):hajimu_null());
            hajimu_array_push(&row,pair);
        }
        hajimu_array_push(&out,row);
    }
    return out;
}
static Value definitions(int,Args a){
    auto dl=node(a);
    check(tag(dl)=="dl","dl要素が必要です");
    using Group=pair<vector<string>,vector<string>>;
    vector<Group> groups;
    Group current;
    size_t remaining=16*1024*1024,count=0;
    auto finish=[&](){
        if(current.first.empty()) return;
        check(!current.second.empty(),"定義のない用語があります");
        groups.push_back(std::move(current));
        current={};
    };
    auto add=[&](Node n){
        auto k=tag(n);
        if(k!="dt"&&k!="dd") return;
        check(++count<=100000,"定義リストの項目数上限");
        if(k=="dt"&&!current.second.empty()) finish();
        check(k=="dt"||!current.first.empty(),"用語のない定義があります");
        auto value=normalizedText(n,"dl");
        consumeText(remaining,value.size());
        (k=="dt"?current.first:current.second).push_back(std::move(value));
    };
    // 複数の用語と複数の説明を直積にせず、元のまとまりで返す。
    for(Node n=xmlFirstElementChild(dl);n;n=xmlNextElementSibling(n)){
        if(tag(n)!="div"){add(n);continue;}
        finish();
        for(Node c=xmlFirstElementChild(n);c;c=xmlNextElementSibling(c)) add(c);
        finish();
    }
    finish();
    auto out=hajimu_array();
    for(auto& group:groups){
        auto row=hajimu_array();
        hajimu_array_push(&row,strings(group.first));
        hajimu_array_push(&row,strings(group.second));
        hajimu_array_push(&out,row);
    }
    return out;
}
static Value metadata(int,Args a){
    auto root=documentRoot(a),head=headOf(root);
    TextRows out;
    if(has(root,"lang")) out.add({"lang",trimmed(prop(root,"lang"))});
    for(Node n=head?xmlFirstElementChild(head):nullptr;n;n=xmlNextElementSibling(n)){
        if(tag(n)=="title") out.add({"title",normalizedText(n)});
        if(tag(n)!="meta") continue;
        if(has(n,"charset")) out.add({"charset",trimmed(prop(n,"charset"))});
        if(!has(n,"content")) continue;
        for(auto key:{"name","property","http-equiv"}){
            auto name=lower(trimmed(prop(n,key)));
            if(name.empty()) continue;
            out.add({name,prop(n,"content")});
            break;
        }
    }
    return out.result();
}
static Value linkRows(Node start,const string& base,bool resources){
    TextRows out;
    for(Node n=start;n;){
        auto k=tag(n);
        bool skip=omitted(n);
        if(!resources&&!skip&&k=="a"&&has(n,"href")){
            auto url=webLink(base,prop(n,"href"));
            if(!url.empty()) out.add({normalizedText(n),url},"リンク抽出上限");
        }else if(resources&&(!skip||(k=="script"&&!has(n,"hidden")))){
            // script は本体をたどらず、外部ファイルの参照だけを拾う。
            auto add=[&](const string& attr,const string& detail){
                auto url=webLink(base,prop(n,attr));
                if(!url.empty()) out.add({k,attr,url,prop(n,detail)});
            };
            if(k=="link") add("href","rel");
            else if(k=="object") add("data","type");
            else if(k=="img"||(k=="input"&&lower(prop(n,"type"))=="image")) add("src","alt");
            else if(k=="video"||k=="audio"||k=="source"||k=="script"||k=="iframe"||
                    k=="track"||k=="embed"){
                add("src","type");
                if(k=="video") add("poster","type");
            }
        }
        if(auto child=skip?nullptr:xmlFirstElementChild(n)){n=child;continue;}
        while(n!=start&&!xmlNextElementSibling(n)) n=parent(n);
        n=n==start?nullptr:xmlNextElementSibling(n);
    }
    return out.result();
}
static Value links(int,Args a){
    return linkRows(node(a),pageUrl(a[1]),false);
}
template<bool resources> static Value pageReferences(int,Args a){
    auto root=documentRoot(a);
    return linkRows(root,documentBase(root,pageUrl(a[1])),resources);
}
static Node formNode(Args a){
    auto form=node(a);
    check(tag(form)=="form","form要素が必要です");
    return form;
}
static Value formTarget(int,Args a){
    auto form=formNode(a);
    auto page=pageUrl(a[1]),action=trimmed(prop(form,"action"));
    // action の省略時は base ではなく、文書自身が送信先になる。
    auto url=action.empty()?page:webLink(documentBase(xmlDocGetRootElement(form->doc),page),action);
    check(!url.empty(),"フォームの送信先URLが不正です");
    auto method=lower(trimmed(prop(form,"method"))),encoding=lower(trimmed(prop(form,"enctype")));
    check(method.empty()||method=="get"||method=="post","GET/POST以外のフォームです");
    if(encoding.empty()) encoding="application/x-www-form-urlencoded";
    check(encoding=="application/x-www-form-urlencoded"||encoding=="multipart/form-data"||
          encoding=="text/plain","フォームの符号化形式が不正です");
    return strings({method=="post"?"POST":"GET",url.substr(0,url.find('#')),encoding});
}
struct FormFields {
    Node form;
    string id;
    TextRows out;
    vector<Node> controls;
    map<string,Node> radios;
    explicit FormFields(Node n):form(n),id(prop(n,"id")){}
    void option(const string& name,Node n){
        if(has(n,"value")){out.add({name,prop(n,"value")});return;}
        string value;
        bool gap=false;
        for(char c:take(xmlNodeGetContent(n))){
            if(space(c)){gap=true;continue;}
            if(gap&&!value.empty()) value+=' ';
            gap=false;
            value+=c;
        }
        out.add({name,value});
    }
    void selectValues(Node n,const string& name){
        bool multiple=has(n,"multiple"),explicitChoice=false;
        Node first=nullptr,chosen=nullptr;
        auto consider=[&](Node item,bool disabled){
            if(tag(item)!="option") return;
            bool enabled=!disabled&&!has(item,"disabled");
            if(enabled&&!first) first=item;
            if(!has(item,"selected")) return;
            explicitChoice=true;
            if(!multiple) chosen=enabled?item:nullptr;
            else if(enabled) option(name,item);
        };
        for(Node c=xmlFirstElementChild(n);c;c=xmlNextElementSibling(c)){
            if(tag(c)!="optgroup"){consider(c,false);continue;}
            bool disabled=has(c,"disabled");
            for(Node o=xmlFirstElementChild(c);o;o=xmlNextElementSibling(o)) consider(o,disabled);
        }
        if(multiple) return;
        if(!explicitChoice){
            auto size=trimmed(prop(n,"size"));
            unsigned int rows=0;
            auto r=from_chars(size.data(),size.data()+size.size(),rows);
            if(r.ec!=errc()||r.ptr!=size.data()+size.size()||rows<=1) chosen=first;
        }
        if(chosen) option(name,chosen);
    }
    void control(Node n,const string& k){
        auto name=prop(n,"name");
        if(name.empty()||has(n,"disabled")) return;
        if(k=="select"){selectValues(n,name);return;}
        if(k=="textarea"){out.add({name,take(xmlNodeGetContent(n))});return;}
        auto type=lower(trimmed(prop(n,"type")));
        if(type=="submit"||type=="reset"||type=="button"||type=="image"||
           type=="password"||type=="file") return;
        bool toggle=type=="checkbox"||type=="radio";
        if(toggle&&!has(n,"checked")) return;
        if(type=="radio"&&radios.at(name)!=n) return;
        out.add({name,toggle&&!has(n,"value")?"on":prop(n,"value")});
    }
    void visit(Node n,bool owned){
        auto k=tag(n);
        if(k=="template"||k=="datalist"||k=="noscript"||k=="script"||k=="style") return;
        if(k=="form") owned=n==form;
        if(k=="input"||k=="select"||k=="textarea"){
            if(has(n,"form")) owned=!id.empty()&&prop(n,"form")==id;
            if(owned){
                controls.push_back(n);
                // 同名のラジオは後から指定された checked を優先する。
                if(k=="input"&&has(n,"checked")&&lower(trimmed(prop(n,"type")))=="radio")
                    radios[prop(n,"name")]=n;
            }
            return;
        }
        // 無効な fieldset でも最初の legend 内は有効。
        bool disabled=k=="fieldset"&&has(n,"disabled");
        for(Node c=xmlFirstElementChild(n);c;c=xmlNextElementSibling(c)){
            if(disabled&&tag(c)!="legend") continue;
            visit(c,owned);
            if(disabled) break;
        }
    }
};
static Value formFields(int,Args a){
    FormFields fields(formNode(a));
    // form 属性で関連付けられた外部の項目も文書順に集める。
    fields.visit(xmlDocGetRootElement(fields.form->doc),false);
    for(Node n:fields.controls) fields.control(n,tag(n));
    return fields.out.result();
}
#define QUERY(f,s) query<f,s>
#include "safe_markup.hpp"

PLUGIN("hajimu_html",
    API("HTMLエスケープ","escape_html",safe_markup::escapeText,1),
    API("帳票文字","escape_report_text",safe_markup::literalText,1),
    API("厳密帳票HTML","report_html_strict",safe_markup::strictHtml,1),
    API("帳票表","report_table",safe_markup::reportTable,2),
    API("帳票HTML","report_html",safe_markup::html,1),
    API("帳票SVG","report_svg",safe_markup::svg,1),
    API("解析","parse",parse,1), API("閉じる","close",release,1),
    API("制限付き解析","parse_limited",parse,4), API("整形テキスト","clean_text",cleanText,1),
    API("表データ","table_rows",extractTable<true>,1), API("表セル","table_cells",extractTable<false>,1),
    API("表見出し","table_headers",tableHeaders,1), API("表レコード","table_records",tableValues<false>,1),
    API("表列","table_column",tableValues<true>,2), API("定義一覧","definitions",definitions,1),
    API("テキスト列","select_texts",selectValues<false>,2), API("属性列","select_attrs",selectValues<true>,3),
    API("リンク一覧","links",links,2),
    API("基準URL","base_url",baseUrl,2), API("メタ情報","metadata",metadata,1),
    API("ページリンク","page_links",pageReferences<false>,2),
    API("リソース一覧","resources",pageReferences<true>,2),
    API("フォーム送信先","form_target",formTarget,2), API("フォーム項目","form_fields",formFields,1),
    API("ルート","root",root,1), API("検索","select",QUERY(false,false),2),
    API("先頭","first",QUERY(false,true),2), API("子孫検索","find",QUERY(true,false),2),
    API("子孫先頭","find_first",QUERY(true,true),2), API("一致","matches",match,2),
    API("属性","attr",attr,2), API("属性一覧","attributes",attrs,1),
    API("テキスト","text",contents,1), API("タグ","tag",nameOf,1),
    API("子要素","children",children,1), API("親","parent",relative<parent>,1),
    API("次","next",relative<xmlNextElementSibling>,1),
    API("前","previous",relative<xmlPreviousElementSibling>,1),
    API("内部HTML","inner_html",dump<true>,1), API("外部HTML","outer_html",dump<false>,1),
    API("URL解決","resolve_url",resolve,2))
