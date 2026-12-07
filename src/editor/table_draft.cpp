#include "table_draft.h"

TableDraft::TableDraft(std::string bytes) : saved_bytes_(std::move(bytes)) {
    std::string_view remaining(saved_bytes_);
    bom_ = remaining.substr(0, utf8_bom.size()) == utf8_bom;
    if (bom_) remaining.remove_prefix(utf8_bom.size());
    while (!remaining.empty()) {
        size_t lf = remaining.find('\n');
        size_t length = lf == remaining.npos ? remaining.size() : lf + 1;
        auto body = remaining.substr(0, lf);
        if (!body.empty() && body.back() == '\r') body.remove_suffix(1);
        auto ending = remaining.substr(body.size(), length - body.size());
        if (lf != remaining.npos && lines_.empty()) newline_ = ending;
        lines_.push_back({std::string(body), std::string(ending), ParseCodeEntry(body)});
        remaining.remove_prefix(length);
    }
    saved_groups_ = CandidateGroups();
}

std::vector<TableDraft::Match> TableDraft::FindCode(std::wstring_view code) const {
    std::vector<Match> matches;
    for (size_t row = 0; row < lines_.size(); ++row) {
        const auto& entry = lines_[row].entry;
        if (entry && entry->code == code) matches.push_back({row, matches.size() + 1, *entry});
    }
    return matches;
}

std::vector<TableDraft::Match> TableDraft::FindWord(std::wstring_view text) const {
    std::vector<Match> matches;
    std::map<std::wstring, size_t> ranks;
    for (size_t row = 0; row < lines_.size(); ++row) {
        const auto& entry = lines_[row].entry;
        if (!entry) continue;
        size_t rank = ++ranks[entry->code];
        if (entry->text == text) matches.push_back({row, rank, *entry});
    }
    return matches;
}

TableDraft::EditResult TableDraft::Add(std::string_view text, std::string_view code) {
    return Insert(std::string(text) + '\t' + std::string(code), std::nullopt);
}

TableDraft::EditResult TableDraft::Recode(size_t row, std::string_view code) {
    const auto& body = lines_.at(row).body;
    return Insert(body.substr(0, body.find('\t') + 1) + std::string(code), row);
}

TableDraft::EditResult TableDraft::Insert(std::string body, std::optional<size_t> from) {
    auto entry = ParseCodeEntry(body);
    if (!entry) return {EditError::invalid_entry};
    if (from && lines_[*from].entry->code == entry->code) return {EditError::none, *from};

    auto matches = FindCode(entry->code);
    for (const auto& match : matches) {
        if (match.entry.text == entry->text) return {EditError::duplicate};
    }
    if (from && (matches.empty() || matches.back().row < *from)) {
        auto& line = lines_[*from];
        line.body = std::move(body);
        line.entry = std::move(entry);
        return {EditError::none, *from};
    }

    size_t row = matches.empty() ? lines_.size() : matches.back().row + 1;
    std::string ending = row > 0 ? lines_[row - 1].ending : newline_;
    if (from) {
        Remove(*from);
        --row;
    }
    lines_.insert(lines_.begin() + row, {std::move(body), std::move(ending), std::move(entry)});
    return {EditError::none, row};
}

void TableDraft::Remove(size_t row) {
    lines_.erase(lines_.begin() + row);
}

size_t TableDraft::Move(size_t row, bool up) {
    auto matches = FindCode(lines_.at(row).entry->code);
    for (size_t i = 0; i < matches.size(); ++i) {
        if (matches[i].row != row) continue;
        if ((up && i == 0) || (!up && i + 1 == matches.size())) break;
        size_t other = matches[up ? i - 1 : i + 1].row;
        std::swap(lines_[row].body, lines_[other].body);
        std::swap(lines_[row].entry, lines_[other].entry);
        return other;
    }
    return row;
}

TableDraft::Groups TableDraft::CandidateGroups() const {
    Groups groups;
    for (const auto& line : lines_) {
        if (line.entry) groups[line.entry->code].push_back(line.entry->text);
    }
    return groups;
}

std::vector<TableDraft::Change> TableDraft::Changes() const {
    auto draft = CandidateGroups();
    std::map<std::wstring, Change> changes;
    for (const auto& [code, before] : saved_groups_) {
        auto after = draft.find(code);
        if (after == draft.end()) changes.emplace(code, Change{code, before, {}});
        else {
            if (before != after->second) changes.emplace(code, Change{code, before, std::move(after->second)});
            draft.erase(after);
        }
    }
    for (auto& [code, after] : draft) changes.emplace(code, Change{code, {}, std::move(after)});
    std::vector<Change> result;
    for (auto& change : changes) result.push_back(std::move(change.second));
    return result;
}

std::string TableDraft::Bytes() const {
    std::string bytes;
    bytes.reserve(saved_bytes_.size());
    if (bom_ || (!lines_.empty() && lines_.front().body.compare(0, utf8_bom.size(), utf8_bom) == 0)) bytes += utf8_bom;
    for (size_t i = 0; i < lines_.size(); ++i) {
        const auto& line = lines_[i];
        bytes += line.body;
        bytes += line.ending;
        if (i + 1 < lines_.size()) {
            // Complete the separator when inserting after an unterminated final line.
            if (line.ending.empty()) bytes += newline_;
            else if (line.ending == "\r") bytes += '\n';
        }
    }
    return bytes;
}
