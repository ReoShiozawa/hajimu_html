#pragma once
// Compile once per query. Match complex selectors from the candidate back to its ancestors.
class Selector {
    using Test=function<bool(Node)>;
    string s;
    Node scope;
    Node anchor=nullptr;
    bool insideHas=false;
    size_t i=0;
    int budget=4000000;
    // Cache each sibling group once per direction and counting mode.
    map<Node,int> positions[4];
    int position(Node n,bool reverse,bool type){
        if(!parent(n)) return 1;
        auto& cache=positions[2*reverse+type];
        auto hit=cache.find(n);
        if(hit!=cache.end()) return hit->second;
        auto step=reverse?xmlPreviousElementSibling:xmlNextElementSibling;
        auto first=reverse?xmlLastElementChild:xmlFirstElementChild;
        map<string,int> counts;
        int index=0;
        for(Node p=first(parent(n));p;p=step(p)){
            tick();
            cache.emplace(p,type?++counts[tag(p)]:++index);
        }
        return cache.at(n);
    }
    Test test;
    void tick(){check(--budget>=0,"CSS探索量上限");}
    char peek(){return i<s.size()?s[i]:0;}
    bool eat(char c){if(peek()!=c) return false; ++i;return true;}
    bool skip(){auto start=i;while(space(peek())) ++i;return i!=start;}
    void require(bool ok){check(ok,"CSS構文エラー: "+to_string(i));}
    static bool letter(unsigned char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c>=128||c=='_'||c=='-';
    }
    string id(){
        string out;
        while(letter(peek()) || (peek()>='0'&&peek()<='9') || peek()=='\\'){
            if(eat('\\')) require(peek()!=0);
            out+=s[i++];
        }
        require(!out.empty());
        return out;
    }
    Test attribute(){
        skip();
        string key=lower(id());
        skip();
        if(eat(']')) return [key](Node n){return has(n,key);};
        char op=peek();
        if(op!='='){require(op && strchr("~|^$*",op));++i;}
        require(eat('='));
        skip();
        string v;
        char q=peek();
        if(eat('"')||eat('\'')){
            while(!eat(q)){
                eat('\\');
                require(peek()!=0);
                v+=s[i++];
            }
        }else v=id();
        skip();
        bool insensitive=eat('i')||eat('I');
        if(insensitive) v=lower(v);
        else if(peek()=='s'||peek()=='S') ++i;
        skip();
        require(eat(']'));
        return [=](Node n){
            if(!has(n,key)) return false;
            auto x=prop(n,key);
            if(insensitive) x=lower(x);
            if(op=='=') return x==v;
            if(op=='|') return x==v||x.rfind(v+"-",0)==0;
            if(v.empty()) return false;
            if(op=='~') return token(x,v);
            if(op=='^') return x.rfind(v,0)==0;
            if(op=='$') return x.size()>=v.size() && !x.compare(x.size()-v.size(),v.size(),v);
            return x.find(v)!=string::npos;
        };
    }
    int number(string x){
        if(!x.empty()&&x[0]=='+'){x.erase(0,1);require(!x.empty()&&x[0]!='-');}
        int v=0;
        auto r=from_chars(x.data(),x.data()+x.size(),v);
        require(r.ec==errc()&&r.ptr==x.data()+x.size());
        return v;
    }
    pair<int,int> formula(){
        require(eat('('));
        string x;
        skip();
        while(!eat(')')){
            require(peek()!=0);
            if(!skip()){x+=s[i++];continue;}
            if(eat(')')) break;
            require(!x.empty());
            bool afterN=x.back()=='n'||x.back()=='N';
            bool afterSign=x.size()>=2&&(x.back()=='+'||x.back()=='-')&&
                           (x[x.size()-2]=='n'||x[x.size()-2]=='N');
            require((afterN&&(peek()=='+'||peek()=='-'))||afterSign);
        }
        x=lower(x);
        if(x=="odd") return {2,1};
        if(x=="even") return {2,0};
        auto p=x.find('n');
        if(p==string::npos) return {0,number(x)};
        auto a=x.substr(0,p),b=x.substr(p+1);
        require(b.empty()||b[0]=='+'||b[0]=='-');
        return {a.empty()||a=="+"?1:a=="-"?-1:number(a),b.empty()?0:number(b)};
    }
    Test pseudo(int depth){
        auto k=lower(id());
        if(k=="has"){
            require(!insideHas&&depth<12&&eat('('));
            insideHas=true;
            auto sub=list(depth+1,true);
            insideHas=false;
            require(eat(')'));
            return [this,sub](Node n){
                anchor=n;
                for(Node p=xmlFirstElementChild(n);p;){
                    if(sub(p)) return true;
                    if(auto child=xmlFirstElementChild(p)){p=child;continue;}
                    while(p!=n&&!xmlNextElementSibling(p)) p=parent(p);
                    p=p==n?nullptr:xmlNextElementSibling(p);
                }
                return false;
            };
        }
        if(k=="not"||k=="is"||k=="where"){
            require(depth<12&&eat('('));
            auto sub=list(depth+1);
            require(eat(')'));
            return [sub,k](Node n){return sub(n)!=(k=="not");};
        }
        if(k=="root") return [](Node n){return !parent(n);};
        if(k=="scope") return [this](Node n){return n==scope;};
        if(k=="empty") return [](Node n){
            for(auto c=n->children;c;c=c->next)
                if(c->type==XML_ELEMENT_NODE||c->type==XML_TEXT_NODE||c->type==XML_CDATA_SECTION_NODE) return false;
            return true;
        };
        bool type=k.find("-of-type")!=string::npos;
        string suffix=type?"-of-type":"-child";
        bool only=k=="only"+suffix, reverse=k=="last"+suffix||k=="nth-last"+suffix;
        pair<int,int> ab{0,1};
        if(k=="nth"+suffix||k=="nth-last"+suffix) ab=formula();
        else require(only||k=="first"+suffix||k=="last"+suffix);
        return [=](Node n){
            if(ab.first||ab.second!=1){
                long long diff=static_cast<long long>(position(n,reverse,type))-ab.second;
                return ab.first?diff%ab.first==0&&diff/ab.first>=0:diff==0;
            }
            auto step=reverse?xmlNextElementSibling:xmlPreviousElementSibling;
            for(Node p=step(n);p;p=step(p)){
                tick();
                if(type&&!xmlStrEqual(p->name,n->name)) continue;
                return false;
            }
            if(only) for(Node p=xmlNextElementSibling(n);p;p=xmlNextElementSibling(p)){
                tick();
                if(!type||xmlStrEqual(p->name,n->name)) return false;
            }
            return true;
        };
    }
    Test compound(int depth){
        auto start=i;
        vector<Test> tests;
        if(!eat('*') && (letter(peek())||peek()=='\\')){
            auto k=lower(id());
            tests.emplace_back([k](Node n){return tag(n)==k;});
        }
        for(;;){
            if(eat('#')){
                auto v=id();
                tests.emplace_back([v](Node n){return prop(n,"id")==v;});
            }else if(eat('.')){
                auto v=id();
                tests.emplace_back([v](Node n){return token(prop(n,"class"),v);});
            }else if(eat('[')) tests.push_back(attribute());
            else if(eat(':')) tests.push_back(pseudo(depth));
            else break;
        }
        require(i!=start);
        return [this,tests=std::move(tests)](Node n){
            tick();
            for(auto& f:tests){tick();if(!f(n)) return false;}
            return true;
        };
    }
    Test list(int depth,bool relative=false){
        vector<Test> groups;
        do{
            skip();
            bool direct=relative&&eat('>');
            skip();
            Test left=compound(depth);
            if(relative){
                left=[this,direct,first=std::move(left)](Node n){
                    if(!first(n)) return false;
                    for(Node p=parent(n);p;p=parent(p)){
                        tick();
                        if(p==anchor) return true;
                        if(direct) break;
                    }
                    return false;
                };
            }
            for(int count=0;;++count){
                bool gap=skip();
                char op=peek();
                if(!op||op==','||op==')') break;
                require(count<48);
                if(strchr(">+~",op)){++i;skip();}
                else {require(gap);op=' ';}
                auto right=compound(depth);
                left=[prev=std::move(left),right=std::move(right),op](Node n){
                    if(!right(n)) return false;
                    auto step=(op=='>'||op==' ')?parent:xmlPreviousElementSibling;
                    for(auto p=step(n);p;p=step(p)){
                        if(prev(p)) return true;
                        if(op=='>'||op=='+') break;
                    }
                    return false;
                };
            }
            groups.push_back(std::move(left));
        }while(eat(','));
        return [groups=std::move(groups)](Node n){
            for(auto& g:groups) if(g(n)) return true;
            return false;
        };
    }
public:
    Selector(string css,Node root):s(std::move(css)),scope(root){
        require(s.size()<=4096);
        test=list(0);
        require(i==s.size());
    }
    bool matches(Node n){return test(n);}
};
