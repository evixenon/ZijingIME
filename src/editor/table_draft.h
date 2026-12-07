#pragma once

#include "code_entry.h"
#include <map>
#include <vector>

class TableDraft {
public:
    struct Match {
        size_t row;
        size_t rank;
        CodeEntry entry;
    };
    using Candidates = std::vector<std::wstring>;
    struct Change {
        std::wstring code;
        Candidates before;
        Candidates after;
    };
    enum class EditError { none, invalid_entry, duplicate };
    struct EditResult {
        EditError error;
        size_t row = 0;
    };

    explicit TableDraft(std::string bytes);
    std::vector<Match> FindCode(std::wstring_view code) const;
    std::vector<Match> FindWord(std::wstring_view text) const;
    EditResult Add(std::string_view text, std::string_view code);
    EditResult Recode(size_t row, std::string_view code);
    void Remove(size_t row);
    size_t Move(size_t row, bool up);
    std::vector<Change> Changes() const;
    std::string Bytes() const;
    const std::string& SavedBytes() const { return saved_bytes_; }

private:
    struct Line {
        std::string body;
        std::string ending;
        std::optional<CodeEntry> entry;
    };
    using Groups = std::map<std::wstring, Candidates>;
    Groups CandidateGroups() const;
    EditResult Insert(std::string body, std::optional<size_t> from);

    std::string saved_bytes_;
    bool bom_;
    std::string newline_ = "\r\n";
    std::vector<Line> lines_;
    Groups saved_groups_;
};
