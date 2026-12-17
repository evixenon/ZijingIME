#pragma once

#include "code_table.h"
#include <functional>

class InputState {
    wchar_t code_[5] = {};
    size_t length_ = 0;
    size_t page_ = 0;
    bool chinese_ = true;
    const CodeTable& table_;

    const std::vector<std::wstring>* Candidates() const { return table_.Find(code_); }
public:
    enum class CommitResult { submitted, retry, target_lost };
    using Submit = std::function<CommitResult(const wchar_t*)>;
    static constexpr size_t page_size = 3;

    explicit InputState(const CodeTable& table) : table_(table) {}
    bool Pending() const { return length_ != 0; }
    bool HasFullCodeCandidate() const { return length_ == 4 && Candidates(); }
    bool Chinese() const { return chinese_; }
    const wchar_t* Code() const { return code_; }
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
    CommitResult Commit(const wchar_t* text, const Submit& submit);
};
