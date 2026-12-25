#include "input_state.h"

size_t InputState::Pages() const {
    const auto* candidates = Candidates();
    return candidates ? (candidates->size() + page_size - 1) / page_size : 0;
}

const wchar_t* InputState::Candidate(size_t index) const {
    const auto* candidates = Candidates();
    size_t offset = page_ * page_size + index;
    return candidates && offset < candidates->size() ? (*candidates)[offset].c_str() : nullptr;
}

void InputState::Cancel() {
    code_.clear();
    page_ = 0;
    search_ = nullptr;
    matches_.clear();
}

void InputState::RefreshSearch() {
    page_ = 0;
    if (search_) matches_ = search_->Find(code_);
}

void InputState::BeginSearch(const SearchTable& table) {
    if (!Pending() || Searching() || !table.Available()) return;
    search_ = &table;
    RefreshSearch();
}

void InputState::SeparateSound() {
    if (!Searching() || code_.size() < 2 || code_.find(L"'") != code_.npos) return;
    code_.insert(2, L"'");
    RefreshSearch();
}

void InputState::TurnPage(bool forward) {
    if (forward && page_ + 1 < Pages()) ++page_;
    if (!forward && page_) --page_;
}

void InputState::Backspace() {
    if (Pending()) code_.pop_back();
    if (!Pending()) Cancel();
    else RefreshSearch();
}

InputState::CommitResult InputState::Commit(const wchar_t* text, const Submit& submit) {
    auto result = submit(text);
    if (result != CommitResult::retry) Cancel();
    return result;
}

InputState::CommitResult InputState::FinishFullCode(const Submit& submit) {
    if (Searching()) return CommitResult::retry;
    if (const auto* candidates = Candidates()) {
        return Commit(candidates->front().c_str(), submit);
    }
    Cancel();
    return CommitResult::submitted;
}

void InputState::Letter(wchar_t letter, const Submit& submit, const std::function<void()>& start_group) {
    if (!chinese_ || !table_.Available() || letter < L'a' || letter > L'z') return;
    if (Searching()) {
        const size_t limit = SearchTable::max_shape + (code_.find(L"'") == code_.npos ? 0 : 3);
        if (code_.size() < limit) {
            code_ += letter;
            RefreshSearch();
        }
        return;
    }
    if (code_.size() == 4 && FinishFullCode(submit) != CommitResult::submitted) return;
    if (!Pending() && start_group) start_group();
    code_ += letter;
    page_ = 0;
    if (code_.size() == 4) {
        const auto* candidates = Candidates();
        if (candidates && candidates->size() == 1) Commit(candidates->front().c_str(), submit);
    }
}

void InputState::Select(size_t index, bool space, const Submit& submit) {
    if (const auto* candidate = Candidate(index)) Commit(candidate, submit);
    else if (space && !Candidates()) Cancel();
}

InputState::CommitResult InputState::CommitCode(const Submit& submit) {
    if (Searching()) return CommitResult::retry;
    return Pending() ? Commit(Code(), submit) : CommitResult::submitted;
}

void InputState::Toggle(const Submit& submit) {
    if (Searching()) Cancel();
    if (CommitCode(submit) == CommitResult::submitted) chinese_ = !chinese_;
}
