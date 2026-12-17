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
    length_ = page_ = 0;
    code_[0] = 0;
}

void InputState::TurnPage(bool forward) {
    if (forward && page_ + 1 < Pages()) ++page_;
    if (!forward && page_) --page_;
}

void InputState::Backspace() {
    if (length_) code_[--length_] = 0;
    page_ = 0;
}

InputState::CommitResult InputState::Commit(const wchar_t* text, const Submit& submit) {
    auto result = submit(text);
    if (result != CommitResult::retry) Cancel();
    return result;
}

InputState::CommitResult InputState::FinishFullCode(const Submit& submit) {
    if (const auto* candidates = Candidates()) {
        return Commit(candidates->front().c_str(), submit);
    }
    Cancel();
    return CommitResult::submitted;
}

void InputState::Letter(wchar_t letter, const Submit& submit, const std::function<void()>& start_group) {
    if (!chinese_ || !table_.Available() || letter < L'a' || letter > L'z') return;
    if (length_ == 4 && FinishFullCode(submit) != CommitResult::submitted) return;
    if (!length_ && start_group) start_group();
    code_[length_++] = letter;
    code_[length_] = 0;
    page_ = 0;
    if (length_ == 4) {
        const auto* candidates = Candidates();
        if (candidates && candidates->size() == 1) Commit(candidates->front().c_str(), submit);
    }
}

void InputState::Select(size_t index, bool space, const Submit& submit) {
    if (const auto* candidate = Candidate(index)) Commit(candidate, submit);
    else if (space && !Candidates()) Cancel();
}

InputState::CommitResult InputState::CommitCode(const Submit& submit) {
    return Pending() ? Commit(code_, submit) : CommitResult::submitted;
}

void InputState::Toggle(const Submit& submit) {
    if (CommitCode(submit) == CommitResult::submitted) chinese_ = !chinese_;
}
