#include "TinyJson.h"
#include <cassert>
#include <cwchar>
int main(){
    const wchar_t* doc=L" [ {\"a\": [false,null,{}],\"\\u0062\":\"x\\n\\u0410\"},-1.5e+4,true ] ";
    assert(tj_valid(doc));
    auto first=tj_first(doc);
    auto value=tj_field(first,L"b");
    wchar_t result[4];
    assert(tj_string(value,result,3)==-1);
    assert(tj_string(value,result,4)==3 && !wcscmp(result,L"x\n\u0410"));
    assert(!tj_field(first,L"z") && !tj_first(L"[]"));
    assert(*tj_next(first)=='-' && !tj_next(tj_next(tj_next(first))));
    const wchar_t* bad[]={L"",L"00",L"[0,]",L"{\"a\" 1}",L"1e",L"true false",L"\"\\u123x\"",L"\"\\",L"[null",L"\"x\n\""};
    for(auto p:bad)assert(!tj_valid(p));
}
