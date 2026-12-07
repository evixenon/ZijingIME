#include "input_state.h"
#include "table_draft.h"
#include <cassert>
#include <fstream>

int main(int argc, char** argv) {
    assert(argc == 2);
    using Error = TableDraft::EditError;
    const std::filesystem::path path = argv[1];
    const std::string original = "\xef\xbb\xbf# comment\r\n甲\tabcd\n\r\n坏行\r\n甲方\tjk";
    TableDraft draft(original);
    assert(draft.Bytes() == original && draft.Changes().empty());
    assert(draft.FindCode(L"abcd").at(0).entry.text == L"甲");
    assert(draft.FindWord(L"甲").size() == 1);

    assert(draft.Add("甲", "ab").error == Error::none);
    assert(draft.FindWord(L"甲").size() == 2);
    assert(draft.FindWord(L"甲").at(1).entry.code == L"ab");
    assert(draft.Add("乙", "abcd").error == Error::none);
    assert(draft.Add("乙", "abcd").error == Error::duplicate);
    assert(draft.Add("# comment", "ab").error == Error::invalid_entry);
    assert(draft.Add("甲\n乙", "ab").error == Error::invalid_entry);
    assert(draft.Add("甲\t", "ab").error == Error::invalid_entry);
    assert(draft.Add("乙", "ABCDE").error == Error::invalid_entry);

    const auto changes = draft.Changes();
    assert(changes.size() == 2 && changes[0].code == L"ab" && changes[0].before.empty());
    assert(changes[1].code == L"abcd" && changes[1].before == TableDraft::Candidates{L"甲"});
    assert((changes[1].after == TableDraft::Candidates{L"甲", L"乙"}));
    draft.Move(draft.FindCode(L"abcd").at(1).row, true);
    auto reverse = draft.FindWord(L"甲");
    assert(reverse[0].entry.code == L"abcd" && reverse[0].rank == 2);
    assert(draft.Recode(reverse[0].row, "ab").error == Error::duplicate);

    const auto reload = [&](CodeTable& table) {
        std::ofstream(path, std::ios::binary) << draft.Bytes();
        assert(table.Load(path));
    };
    CodeTable table;
    InputState input(table);
    std::wstring submitted;
    auto type = [&](std::wstring_view code) {
        for (wchar_t key : code) input.Letter(key, [&](const wchar_t* word) {
            submitted += word;
            return InputState::CommitResult::submitted;
        });
    };
    reload(table);
    type(L"abcd");
    assert(input.Pending() && submitted.empty());
    input.Cancel();
    type(L"abcda");
    assert(submitted == L"乙" && std::wstring_view(input.Code()) == L"a");
    input.Cancel();

    assert(draft.Recode(draft.FindCode(L"abcd").at(1).row, "efgh").error == Error::none);
    reload(table);
    type(L"abcdefgh");
    assert(submitted == L"乙乙甲" && !input.Pending());
    draft.Remove(draft.FindCode(L"efgh").at(0).row);
    assert(draft.FindWord(L"甲").size() == 1 && draft.FindWord(L"甲").at(0).entry.code == L"ab");
    assert(draft.Bytes() == "\xef\xbb\xbf# comment\r\n乙\tabcd\n\r\n坏行\r\n甲方\tjk\r\n甲\tab");
    reload(table);
    assert(!table.Find(L"efgh"));

    TableDraft duplicates("甲\tabcd\r\n\xff\tjk\n甲\tabcd\n乙\tefgh");
    assert(duplicates.FindWord(L"甲").size() == 2);
    assert(duplicates.Recode(duplicates.FindWord(L"甲").at(0).row, "efgh").error == Error::none);
    assert(duplicates.Bytes() == "\xff\tjk\n甲\tabcd\n乙\tefgh\r\n甲\tefgh");
    TableDraft reopened(duplicates.Bytes());
    assert(reopened.Changes().empty() && reopened.FindWord(L"甲").size() == 2);
    reopened.Remove(reopened.FindCode(L"abcd").at(0).row);
    const auto deleted = reopened.Changes();
    assert(deleted.size() == 1 && deleted[0].code == L"abcd" && deleted[0].after.empty());

    std::ofstream(path, std::ios::binary) << "旧\tabcd\n次\tabcd\n原\ta\n";
    assert(table.Load(path));
    submitted.clear();
    size_t reloads = 0;
    auto start_group = [&] {
        ++reloads;
        assert(table.Load(path));
    };
    auto submit = [&](const wchar_t* word) {
        submitted += word;
        return InputState::CommitResult::submitted;
    };
    input.Letter(L'a', submit, start_group);
    std::ofstream(path, std::ios::binary) << "新\tabcd\n新组\ta\n";
    for (wchar_t key : std::wstring_view(L"bcd")) input.Letter(key, submit, start_group);
    assert(reloads == 1 && submitted.empty() && std::wstring_view(input.Candidate(0)) == L"旧");
    input.Letter(L'a', submit, start_group);
    assert(reloads == 2 && submitted == L"旧" && std::wstring_view(input.Candidate(0)) == L"新组");
}
