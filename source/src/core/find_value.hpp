#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <vector>

namespace finder {
inline std::string normalize(std::string s) {
    for(char& c:s){
        if(c>='A'&&c<='Z')c+=32;
        if(c=='_'||c=='-'||c=='/'||c=='|')c=' ';
    }
    for(size_t n=0;(n=s.find("colour",n))!=std::string::npos;)s.erase(n+4,1);
    return s;
}
struct Destination {
    int page=0,action=0,arg=0,kind=-1;
    std::string label,context,key,terms;
    bool operator==(const Destination&) const=default;
};
inline std::vector<int> rank(const std::vector<Destination>& entries,std::string query){
    query=normalize(query);
    std::vector<std::string> words;
    for(size_t n=0;n<query.size();){
        size_t end=query.find(' ',n);
        if(end!=n)words.push_back(query.substr(n,end-n));
        if(end==std::string::npos)break;
        n=end+1;
    }
    std::vector<std::pair<int,int>> scores;
    for(int i=0;i<int(entries.size());++i){
        const auto& e=entries[i];
        int score=0;
        for(const auto& word:words){
            auto at=e.terms.find(word);
            if(at==std::string::npos){score=-1;break;}
            score+=at==0?12:e.terms[at-1]==' '?8:3;
        }
        if(score<0)continue;
        if(!words.empty()&&e.terms.starts_with(query))score+=20;
        scores.emplace_back(-score,i);
    }
    std::sort(scores.begin(),scores.end());
    std::vector<int> result;
    for(auto pair:scores)result.push_back(pair.second);
    return result;
}
struct Range {
    float low=0,high=0;
    std::string unit;
    bool operator==(const Range&) const=default;
    bool fraction(std::string s,float& result) const {
        if(!(high>low)||s.empty()||s.size()>32)return false;
        if(s[0]=='+'){s.erase(0,1);if(!s.empty()&&s[0]=='-')return false;}
        if(s.empty())return false;
        bool point=false;
        for(size_t i=0;i<s.size();++i){
            char& c=s[i];
            if(i==0&&c=='-')continue;
            if(!point&&(c=='.'||c==',')){point=true;c='.';continue;}
            if(c<'0'||c>'9')return false;
        }
        float x=0;
        auto r=std::from_chars(s.data(),s.data()+s.size(),x,std::chars_format::fixed);
        if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(x))return false;
        result=std::clamp((x-low)/(high-low),0.f,1.f);
        return std::isfinite(result);
    }
};
}
