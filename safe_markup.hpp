#pragma once
#include <set>

// HTML/SVGの構造を「そのまま信用」せず、許可した部品だけを新しい文字列へ組み立てる。
namespace safe_markup {
constexpr size_t inputLimit=1024*1024, outputLimit=6*1024*1024;
static void add(string& dest,const string& value){
    check(value.size()<=outputLimit-dest.size(),"帳票文字列の容量上限");
    dest+=value;
}
static string escape(const string& source){
    check(source.size()<=inputLimit,"文字列上限");
    check(xmlCheckUTF8(BAD_CAST source.c_str())!=0,"UTF-8が必要です");
    string result;
    for(char c:source){
        switch(c){
            case '&':result+="&amp;";break;
            case '<':result+="&lt;";break;
            case '>':result+="&gt;";break;
            case '"':result+="&quot;";break;
            case '\'':result+="&#39;";break;
            default: result+=c;break;
        }
    }
    return result;
}
static Value escapeText(int,Args a){return textValue(escape(str(a[0])));}
// 帳票用の文字列を原文と同じDOM文字列に戻せるようにする。
// 生のCRはHTML/XMLの改行正規化でLFになるので、文字参照にする。
static string literal(const string& source){
    check(source.size()<=inputLimit&&xmlCheckUTF8(BAD_CAST source.c_str()),"UTF-8文字列上限");
    for(size_t offset=0;offset<source.size();){
        int n=int(min<size_t>(4,source.size()-offset));
        int cp=xmlGetUTF8Char(BAD_CAST(source.data()+offset),&n);
        const int canonical=cp<0x80?1:cp<0x800?2:cp<0x10000?3:4;
        check(n==canonical&&(cp==9||cp==10||cp==13||(cp>=0x20&&cp<=0xd7ff)||
            (cp>=0xe000&&cp<=0xfffd)||(cp>=0x10000&&cp<=0x10ffff)),"帳票では使用できない文字です");
        offset+=size_t(n);
    }
    string escaped=escape(source),out;
    for(char c:escaped){
        if(c=='\r')add(out,"&#13;");else out+=c;
    }
    return out;
}
static Value literalText(int,Args a){return textValue(literal(str(a[0])));}


static const set<string> formatting={
    "div","span","p","h1","h2","h3","h4","h5","h6","strong","em","b","i","u","s","br","hr",
    "pre","code","blockquote","ul","ol","li","dl","dt","dd","table","thead","tbody","tfoot",
    "tr","th","td","caption","small","sub","sup"
};
static void htmlNodes(Node n,string& out,unsigned depth,size_t& count){
    check(depth<=64,"HTMLの深さ上限");
    for(;n;n=n->next){
        check(++count<=100000,"HTMLのノード上限");
        if(n->type==XML_TEXT_NODE){
            if(n->content) add(out,escape((const char*)n->content));
            continue;
        }
        if(n->type!=XML_ELEMENT_NODE||n->ns) continue;
        string t=(const char*)n->name;
        if(!formatting.count(t)) continue; // 未許可要素は子も出力しない
        add(out,"<"+t+">");
        if(t=="br"||t=="hr") continue;
        htmlNodes(n->children,out,depth+1,count);
        add(out,"</"+t+">");
    }
}
static Value html(int,Args a){
    const auto source=str(a[0]);
    check(source.size()<=inputLimit,"入力上限");
    if(source.empty()) return textValue("");
    int opts=HTML_PARSE_NONET|HTML_PARSE_NOERROR|HTML_PARSE_NOWARNING;
    unique_ptr<xmlDoc,decltype(&xmlFreeDoc)> doc(htmlReadMemory(source.data(),int(source.size()),nullptr,"UTF-8",opts),xmlFreeDoc);
    check(bool(doc),"HTML解析失敗");
    Node root=xmlDocGetRootElement(doc.get());
    Node body=nullptr;
    for(Node n=root?root->children:nullptr;n;n=n->next)
        if(n->type==XML_ELEMENT_NODE&&string((const char*)n->name)=="body") {body=n;break;}
    string out;
    size_t count=0;
    if(body) htmlNodes(body->children,out,0,count);
    return textValue(out);
}

static void strictNodes(Node n,string& out,unsigned depth,size_t& count){
    check(depth<=64,"厳密帳票の深さ上限");
    for(;n;n=n->next){
        check(++count<=100000,"厳密帳票のノード上限");
        if(n->type==XML_TEXT_NODE){
            if(n->content)add(out,literal((const char*)n->content));
            continue;
        }
        check(n->type==XML_ELEMENT_NODE&&!n->ns&&!n->nsDef&&!n->properties,
              "帳票で許可されないノード・属性です");
        const string tag=(const char*)n->name;
        check(formatting.count(tag)!=0,"帳票で許可されない要素です");
        add(out,"<"+tag+">");
        if(tag=="br"||tag=="hr"){
            check(!n->children,"空要素の子は非対応");
            continue;
        }
        strictNodes(n->children,out,depth+1,count);
        add(out,"</"+tag+">");
    }
}
static Value strictHtml(int,Args a){
    const auto input=str(a[0]);
    check(input.size()<=inputLimit&&input.find("<!DOCTYPE")==string::npos&&
          input.find("<!ENTITY")==string::npos,"厳密帳票の入力上限/DTD非対応");
    // XML断片として厳密に解析し、HTMLのエラー回復による未知タグの黙認を避ける。
    const string wrapped="<report-fragment>"+input+"</report-fragment>";
    unique_ptr<xmlDoc,decltype(&xmlFreeDoc)> doc(xmlReadMemory(wrapped.data(),int(wrapped.size()),nullptr,
        "UTF-8",XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING),xmlFreeDoc);
    check(bool(doc)&&!doc->intSubset&&!doc->extSubset,"厳密帳票の構文が不正です");
    Node root=xmlDocGetRootElement(doc.get());
    check(root&&xmlStrEqual(root->name,BAD_CAST "report-fragment"),"厳密帳票の構文が不正です");
    string out;size_t count=0;
    strictNodes(root->children,out,0,count);
    return textValue(out);
}
static Value reportTable(int,Args a){
    int width=len(a[0]),rows=len(a[1]);
    check(width>=1&&width<=128&&rows<=4096&&size_t(width)*size_t(rows+1)<=50000,"表帳票のサイズ上限");
    string out="<table><thead><tr>";
    size_t budget=inputLimit;
    auto cell=[&](const Value& value,const char* tag,bool allowNull){
        string source;
        if(!(allowNull&&value.type==VALUE_NULL))source=str(value);
        check(source.size()<=budget,"表帳票の文字列合計上限");
        budget-=source.size();
        add(out,string("<")+tag+">");add(out,literal(source));add(out,string("</")+tag+">");
    };
    for(int i=0;i<width;i++)cell(at(a[0],i),"th",false);
    add(out,"</tr></thead><tbody>");
    for(int row=0;row<rows;row++){
        const Value& values=at(a[1],row);
        check(len(values)==width,"表帳票の行幅が不正");
        add(out,"<tr>");
        for(int col=0;col<width;col++)cell(at(values,col),"td",true);
        add(out,"</tr>");
    }
    add(out,"</tbody></table>");
    return textValue(out);
}
static const set<string> svgElements={"svg","g","line","rect","circle","ellipse","polyline","polygon","path","text","title","desc"};
static const set<string> numeric={"x","y","x1","y1","x2","y2","cx","cy","r","rx","ry","width","height",
                                  "stroke-width","opacity","fill-opacity","stroke-opacity","font-size"};
static bool boundedNumbers(const string& value,bool multi=false){
    if(value.empty()||value.size()>4096) return false;
    const char* p=value.c_str();
    int count=0;
    while(*p){
        if(!strchr("0123456789+.-",*p)) return false;
        char* end;
        double n=strtod(p,&end);
        if(end==p||!isfinite(n)||abs(n)>1000000) return false;
        if(++count>1024) return false;
        if(!multi) return !*end;
        p=end;
        while(*p==' '||*p==',') p++;
    }
    return count>0;
}
static bool colour(const string& s){
    return s=="none"||s=="black"||s=="white"||
      ((s.size()==4||s.size()==7)&&s[0]=='#'&&s.substr(1).find_first_not_of("0123456789abcdefABCDEF")==string::npos);
}
static bool attribute(const string& key,const string& value){
    if(numeric.count(key)) return boundedNumbers(value);
    if(key=="viewBox"||key=="points") return boundedNumbers(value,true);
    if(key=="fill"||key=="stroke") return colour(value);
    // dの命令・数値・区切りだけ。式、URL、参照、イベント属性は許可しない。
    if(key=="d"){
        if(value.empty()||value.size()>4096) return false;
        const char* p=value.c_str();
        unsigned numbers=0;
        while(*p){
            if(strchr("MmZzLlHhVvCcSsQqTtAa, ",*p)){p++;continue;}
            if(!strchr("0123456789+.-",*p)) return false;
            char* end;
            double n=strtod(p,&end);
            if(end==p||!isfinite(n)||abs(n)>1000000||++numbers>1024) return false;
            // strtodのC形式である16進数、nan、locale区切り等は出力しない。
            for(const char* q=p;q<end;q++) if(!strchr("0123456789eE+.-",*q)) return false;
            p=end;
        }
        return true;
    }
    if(key=="text-anchor") return value=="start"||value=="middle"||value=="end";
    return false;
}
static void svgNodes(Node n,string& out,unsigned depth,size_t& count){
    check(depth<=48,"SVGの深さ上限");
    for(;n;n=n->next){
        check(++count<=20000,"SVGノード上限");
        if(n->type==XML_TEXT_NODE){
            if(n->content) add(out,literal((const char*)n->content));
            continue;
        }
        if(n->type==XML_COMMENT_NODE) continue;
        check(n->type==XML_ELEMENT_NODE && n->ns && xmlStrEqual(n->ns->href,BAD_CAST "http://www.w3.org/2000/svg"),"SVG名前空間以外は非対応");
        string t=(const char*)n->name;
        check(svgElements.count(t)!=0,"未対応SVG要素");
        add(out,"<"+t);
        if(t=="svg") add(out," xmlns=\"http://www.w3.org/2000/svg\"");
        for(auto a=n->properties;a;a=a->next){
            check(!a->ns,"名前空間付き属性は非対応");
            string k=(const char*)a->name;
            string v=take(xmlNodeListGetString(n->doc,a->children,1));
            check(attribute(k,v),"未対応SVG属性または値");
            add(out," "+k+"=\""+escape(v)+"\"");
        }
        add(out,">");svgNodes(n->children,out,depth+1,count);add(out,"</"+t+">");
    }
}
static Value svg(int,Args a){
    auto source=str(a[0]);
    check(source.size()<=inputLimit && source.find("<!DOCTYPE")==string::npos &&
          source.find("<!ENTITY")==string::npos,"SVG入力上限/DTD非対応");
    unique_ptr<xmlDoc,decltype(&xmlFreeDoc)> doc(xmlReadMemory(source.data(),int(source.size()),nullptr,"UTF-8",
        XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING),xmlFreeDoc);
    check(bool(doc)&&!doc->intSubset&&!doc->extSubset,"SVG解析失敗");
    Node root=xmlDocGetRootElement(doc.get());
    check(root&&xmlStrEqual(root->name,BAD_CAST "svg")&&!root->next,"SVGルートを指定してください");
    string out;size_t count=0;svgNodes(root,out,0,count);return textValue(out);
}
}
