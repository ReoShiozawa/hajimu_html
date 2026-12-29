#include "common.hpp"
#include <libxml/HTMLparser.h>
#include <libxml/HTMLtree.h>
#include <libxml/parser.h>
#include <libxml/xmlmemory.h>
#include <libxml/xmlstring.h>
#include <libxml/uri.h>
#include <functional>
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
template<bool scoped,bool first> static Value query(int,Args a){
    Document* d;
    Node start;
    if(scoped) tie(d,start)=lookup(a[0]);
    else {
        d=docs.get(a[0]).get();
        start=xmlDocGetRootElement(d->doc.get());
    }
    Selector sel(str(a[1]),start);
    vector<Node> hits;
    for(Node n=scoped?xmlFirstElementChild(start):start;n;){
        if(sel.matches(n)){
            if(first) return handle(d,n);
            check(hits.size()<100000,"一致件数上限");
            hits.push_back(n);
        }
        if(auto child=xmlFirstElementChild(n)){n=child;continue;}
        while(n!=start&&!xmlNextElementSibling(n)) n=parent(n);
        n=n==start?nullptr:xmlNextElementSibling(n);
    }
    if(first) return hajimu_null();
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
static Value cleanText(int,Args a){
    Node start=node(a);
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
            auto k=tag(n);
            skip=k=="script"||k=="style"||k=="template"||k=="noscript"||has(n,"hidden");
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
    return textValue(out);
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
#define QUERY(f,s) query<f,s>
PLUGIN("hajimu_html",
    API("解析","parse",parse,1), API("閉じる","close",release,1),
    API("制限付き解析","parse_limited",parse,4), API("整形テキスト","clean_text",cleanText,1),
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
