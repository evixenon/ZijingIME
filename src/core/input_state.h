#pragma once

#include "code_table.h"
#include <functional>

class InputState {
    std::wstring code_;
    const SearchTable* search_ = nullptr;
    std::vector<std::wstring> matches_;
    size_t page_ = 0;
    bool chinese_ = true;
    const CodeTable& table_;

    const std::vector<std::wstring>* Candidates() const { return search_ ? &matches_ : table_.Find(Code()); }
public:
    enum class CommitResult { submitted, retry, target_lost };
    using Submit = std::function<CommitResult(const wchar_t*)>;
    static constexpr size_t page_size = 3;

    explicit InputState(const CodeTable& table) : table_(table) {}
    bool Pending() const { return !code_.empty(); }
    bool HasFullCodeCandidate() const { return !Searching() && code_.size() == 4 && Candidates(); }
    bool Searching() const { return search_ != nullptr; }
    void BeginSearch(const SearchTable& table);
    void SeparateSound();
    bool Chinese() const { return chinese_; }
    const wchar_t* Code() const { return code_.c_str(); }
    size_t Page() const { return page_; }
    size_t Pages() const;
    const wchar_t* Candidate(size_t index) const;
    void Cancel();
    void ResetPage() { page_ = 0; }
    void TurnPage(bool forward);
    void Backspace();
    CommitResult FinishFullCode(const Submit& submit);
    CommitResult CommitCode(const Submit& submit);
    void Letter(wchar_t letter, const Submit& submit, const std::function<void()>& start_group = {});
    void Select(size_t index, bool space, const Submit& submit);
    void Toggle(const Submit& submit);
private:
    void RefreshSearch();
    CommitResult Commit(const wchar_t* text, const Submit& submit);
};
