#include "input_state.h"
#include <cassert>
#include <fstream>

using Words = std::vector<std::wstring>;

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::filesystem::path path = argv[1];
    std::ofstream(path) << "普通\tzu\n自动\tfkkk\n";
    CodeTable normal;
    assert(normal.Load(path));
    InputState input(normal);
    SearchTable search;
    using Result = InputState::CommitResult;
    std::wstring text;
    auto submit = [&](const wchar_t* value) { text += value; return Result::submitted; };
    auto type = [&](std::wstring_view keys) { for (auto c : keys) input.Letter(c, submit); };
    type(L"z");
    assert(!input.Candidate(0));
    type(L"u");
    input.BeginSearch(search);
    assert(!input.Searching() && input.Candidate(0) == std::wstring(L"普通"));
    std::ofstream(path) << "两个\tzu\tvi\tzu\n";
    assert(!search.Load(path));
    std::ofstream(path) << "一\tzx\tvi\tzux\n二\tzu\tvi\t\n傻\trw\tua\trpkxbw rpw\n"
                          "操\tfm\tcc\tfkkkm\n跖\tzu\tvi\tzu\n𠮷\tzu\tji vi\tzu\n";
    assert(search.Load(path));
    assert(search.Find(L"vi'zu") == Words({L"跖", L"𠮷", L"二", L"一"}));
    assert(search.Find(L"ji'") == Words({L"𠮷"}));
    assert(search.Describe(L"𠮷").find(L"ji vi") != std::wstring::npos);
    input.BeginSearch(search);
    assert(input.Searching() && input.Pages() == 2);
    input.TurnPage(true);
    assert(input.Candidate(0) == std::wstring(L"一"));
    input.Backspace();
    assert(input.Searching() && input.Page() == 0);
    input.SeparateSound();
    input.Backspace();
    assert(!input.Pending() && !input.Searching());
    input.BeginSearch(search);
    assert(!input.Searching());
    type(L"viz");
    input.BeginSearch(search);
    input.SeparateSound();
    input.SeparateSound();
    assert(std::wstring(input.Code()) == L"vi'z" && !input.HasFullCodeCandidate());
    type(L"u");
    input.CommitCode(submit);
    input.FinishFullCode(submit);
    assert(text.empty() && input.Searching());
    input.Select(1, false, [](const wchar_t*) { return Result::retry; });
    assert(input.Searching());
    input.Select(1, false, submit);
    assert(text == L"𠮷" && !input.Pending() && !input.Searching());
    type(L"fk");
    input.BeginSearch(search);
    type(L"kkm");
    assert(text == L"𠮷" && input.Candidate(0) == std::wstring(L"操"));
    input.Select(0, true, submit);
    type(L"fkkk");
    assert(text == L"𠮷操自动" && !input.Pending());
    type(L"ua");
    input.BeginSearch(search);
    input.SeparateSound();
    type(L"rpw");
    assert(input.Candidate(0) == std::wstring(L"傻"));
    type(L"x");
    input.Select(0, true, submit);
    assert(!input.Pages() && input.Searching());
    input.Toggle(submit);
    assert(!input.Pending() && !input.Chinese() && text == L"𠮷操自动");

    const auto real = "data/search/build/search.tsv";
    if (std::filesystem::exists(real)) {
        assert(search.Load(real));
        assert(search.Find(L"vi'zu") == Words({L"跖", L"迣", L"遟", L"跂", L"遲"}));
        assert(search.Find(L"zu").size() == 117);
        assert(search.Find(L"rpw") == Words({L"傻"}));
        assert(search.Find(L"ua'rpw") == Words({L"傻"}));
        assert(search.Find(L"fkkkm") == Words({L"操"}));
    }
}
