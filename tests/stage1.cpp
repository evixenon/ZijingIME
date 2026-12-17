#include "input_state.h"
#include <cassert>
#include <cwchar>
#include <fstream>
#include <string_view>

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::filesystem::path path = argv[1];
    std::ofstream(path, std::ios::binary)
        << "\xef\xbb\xbf# comment\r\n一\tabcd\nmissing tab\n二\tabcd\n三\tabcd\n四\tabcd\n"
           "你好\tnihc\n似懂非懂\tsdf\n新\ts\n𠮷\tj\n个人词条\toovv\n不合法\tA\n\xed\xa0\x80\tx\n";
    CodeTable table;
    assert(table.Load(path));
    assert(!table.Find(L"A") && !table.Find(L"x"));
    assert(*table.Find(L"abcd") == (std::vector<std::wstring>{L"一", L"二", L"三", L"四"}));
    assert(table.Find(L"j")->front() == L"𠮷");
    assert(!table.Load(path / "missing") && table.Available() && table.Find(L"nihc"));
    CodeTable unavailable;
    assert(!unavailable.Load(path / "missing") && !unavailable.Available());

    InputState input(table);
    using Result = InputState::CommitResult;
    std::wstring text;
    auto result = Result::submitted;
    const auto submit = [&](const wchar_t* value) {
        if (result == Result::submitted) text += value;
        return result;
    };
    const auto type = [&](std::wstring_view code) { for (wchar_t key : code) input.Letter(key, submit); };
    const auto coded = [&](const wchar_t* code) { return wcscmp(input.Code(), code) == 0; };

    type(L"nih");
    assert(coded(L"nih") && text.empty());
    type(L"c");
    assert(!input.Pending() && text == L"你好");
    type(L"sdff");
    assert(coded(L"sdff") && !input.Candidate(0));
    input.Backspace();
    assert(coded(L"sdf") && wcscmp(input.Candidate(0), L"似懂非懂") == 0);
    type(L"g");
    assert(coded(L"sdfg") && !input.Candidate(0) && text == L"你好");
    input.Select(0, true, submit);
    assert(!input.Pending());
    type(L"abcd");
    input.TurnPage(false);
    assert(coded(L"abcd") && input.Page() == 0 && text == L"你好");
    input.TurnPage(true);
    input.TurnPage(true);
    assert(coded(L"abcd") && input.Page() == 1 && wcscmp(input.Candidate(0), L"四") == 0);
    input.TurnPage(false);
    assert(input.Page() == 0 && wcscmp(input.Candidate(0), L"一") == 0);
    input.TurnPage(true);
    result = Result::retry;
    type(L"s");
    assert(coded(L"abcd") && input.Page() == 1 && text == L"你好");
    result = Result::submitted;
    type(L"s");
    assert(coded(L"s") && input.Page() == 0 && text == L"你好一");
    input.Select(0, true, submit);
    assert(!input.Pending() && text == L"你好一新");
    type(L"abcd");
    input.TurnPage(true);
    input.Select(0, false, submit);
    assert(!input.Pending() && text == L"你好一新四");

    type(L"zzzzs");
    assert(coded(L"s"));
    input.Backspace();
    assert(!input.Pending());
    for (auto code : {L"z", L"zzzz"}) {
        type(code);
        input.TurnPage(true);
        input.TurnPage(false);
        assert(coded(code) && input.Page() == 0 && !input.Candidate(0));
        input.Select(0, true, submit);
        assert(!input.Pending() && text == L"你好一新四");
    }
    type(L"nih");
    result = Result::retry;
    input.Toggle(submit);
    assert(coded(L"nih") && input.Chinese());
    result = Result::submitted;
    input.Toggle(submit);
    type(L"s");
    assert(!input.Chinese() && !input.Pending() && text == L"你好一新四nih");
    input.Toggle(submit);
    assert(input.Chinese());
    result = Result::retry;
    type(L"nihc");
    assert(coded(L"nihc") && text == L"你好一新四nih");
    result = Result::target_lost;
    type(L"s");
    assert(!input.Pending() && text == L"你好一新四nih");

    text.clear();
    result = Result::submitted;
    for (const auto* code : {L"sdf", L"abcd", L"zzzz"}) {
        type(code);
        input.TurnPage(true);
        const auto page = input.Page();
        result = Result::retry;
        assert(input.CommitCode(submit) == Result::retry);
        assert(coded(code) && input.Page() == page && text.empty());
        result = Result::submitted;
        assert(input.CommitCode(submit) == Result::submitted);
        assert(!input.Pending() && input.Page() == 0 && input.Chinese() && text == code);
        text.clear();
    }
    type(L"nih");
    result = Result::target_lost;
    assert(input.CommitCode(submit) == Result::target_lost);
    assert(!input.Pending() && text.empty());
    assert(input.CommitCode(submit) == Result::submitted);

    assert(table.Find(L"oovv")->front() == L"个人词条");
    assert(table.Load(path, L"Zijing IME test build"));
    result = Result::submitted;
    text.clear();
    type(L"oov");
    assert(input.Pending() && text.empty());
    type(L"v");
    assert(!input.Pending() && text == L"Zijing IME test build");
}
