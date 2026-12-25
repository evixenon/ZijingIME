#include "input_state.h"
#include <fcitx-utils/utf8.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <cctype>
#include <cstdlib>
#include <sys/stat.h>

namespace {
using namespace fcitx;

std::string Utf8(const wchar_t* text) {
    std::string result;
    while (*text) result += utf8::UCS4ToUTF8(*text++);
    return result;
}

std::filesystem::path TablePath() {
    const char* data = std::getenv("XDG_DATA_HOME");
    if (data && *data == '/') return std::filesystem::path(data) / "zijing/default.tsv";
    const char* home = std::getenv("HOME");
    if (home && *home == '/') return std::filesystem::path(home) / ".local/share/zijing/default.tsv";
    return {};
}

struct State : InputContextProperty {
    explicit State(const CodeTable& table) : input(table) {}
    InputState input;
};

class Choice : public CandidateWord {
    const FactoryFor<State>& factory_;
    size_t index_;
public:
    Choice(const FactoryFor<State>& factory, size_t index, const wchar_t* text)
        : CandidateWord(Text(Utf8(text))), factory_(factory), index_(index) {}
    void select(InputContext* ic) const override;
};

InputState::Submit Submit(InputContext* ic) {
    return [ic](const wchar_t* text) {
        ic->commitString(Utf8(text));
        return InputState::CommitResult::submitted;
    };
}

void Render(InputContext* ic, const FactoryFor<State>& factory) {
    auto& input = ic->propertyFor(&factory)->input;
    auto& panel = ic->inputPanel();
    panel.reset();
    if (input.Pending()) {
        auto code = Utf8(input.Code());
        if (input.Searching()) code.insert(0, code.find('\'') == code.npos ? "形  " : "音形  ");
        if (input.Pages() > 1) {
            code += "  " + std::to_string(input.Page() + 1) + "/" + std::to_string(input.Pages());
        }
        panel.setAuxUp(Text(code));
        if (input.Candidate(0)) {
            auto list = std::make_unique<CommonCandidateList>();
            list->setPageSize(InputState::page_size);
            list->setLabels({"1. ", "2. ", "3. "});
            list->setLayoutHint(CandidateLayoutHint::Horizontal);
            for (size_t i = 0; i < InputState::page_size; ++i) {
                if (auto text = input.Candidate(i)) list->append<Choice>(factory, i, text);
            }
            list->setGlobalCursorIndex(0);
            panel.setCandidateList(std::move(list));
        }
    }
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
}

void Choice::select(InputContext* ic) const {
    if (!ic->hasFocus() || ic->capabilityFlags().testAny(CapabilityFlag::PasswordOrSensitive)) return;
    ic->propertyFor(&factory_)->input.Select(index_, false, Submit(ic));
    Render(ic, factory_);
}

class Zijing : public InputMethodEngine {
    const std::filesystem::path path_ = TablePath();
    struct stat loaded_ {};
    CodeTable table_;
    SearchTable search_;
    FactoryFor<State> factory_{[this](InputContext&) { return new State(table_); }};

    void Reload() {
        struct stat file;
        if (stat(path_.c_str(), &file) || !S_ISREG(file.st_mode)) return;
        if (table_.Available() && loaded_.st_dev == file.st_dev && loaded_.st_ino == file.st_ino &&
            loaded_.st_size == file.st_size && loaded_.st_mtim.tv_sec == file.st_mtim.tv_sec &&
            loaded_.st_mtim.tv_nsec == file.st_mtim.tv_nsec) return;
        if (table_.Load(path_)) loaded_ = file;
    }

public:
    explicit Zijing(InputContextManager& manager) {
        manager.registerProperty("zijingState", &factory_);
    }

    void reset(const InputMethodEntry&, InputContextEvent& event) override {
        auto* ic = event.inputContext();
        ic->propertyFor(&factory_)->input.Cancel();
        Render(ic, factory_);
    }

    void keyEvent(const InputMethodEntry& entry, KeyEvent& event) override {
        if (event.isRelease()) return;
        auto* ic = event.inputContext();
        auto& input = ic->propertyFor(&factory_)->input;
        if (ic->capabilityFlags().testAny(CapabilityFlag::PasswordOrSensitive)) {
            if (input.Pending()) reset(entry, event);
            return;
        }
        const auto key = event.key();
        const auto sym = key.sym();
        if (key.isModifier()) return;
        if (key.isLAZ() && !key.hasModifier()) {
            if (!table_.Available()) Reload();
            if (!table_.Available()) return;
            input.Letter(sym, Submit(ic), [this] { Reload(); });
        } else if (!input.Pending()) {
            return;
        } else if (key.check(FcitxKey_grave)) {
            if (search_.Available() || search_.Load(path_.parent_path() / "search.tsv")) input.BeginSearch(search_);
        } else if (input.Searching() && key.check(FcitxKey_apostrophe)) {
            input.SeparateSound();
        } else if (key.check(FcitxKey_Escape)) {
            input.Cancel();
        } else if (key.check(FcitxKey_BackSpace)) {
            input.Backspace();
        } else if (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter)) {
            input.CommitCode(Submit(ic));
        } else if (key.check(FcitxKey_space)) {
            input.Select(0, true, Submit(ic));
        } else if (!key.hasModifier() && sym >= FcitxKey_1 && sym <= FcitxKey_3) {
            input.Select(sym - FcitxKey_1, false, Submit(ic));
        } else if (key.check(FcitxKey_Page_Up) || key.check(FcitxKey_minus) || key.check(FcitxKey_KP_Subtract)) {
            input.TurnPage(false);
        } else if (key.check(FcitxKey_Page_Down) || key.check(FcitxKey_equal) || key.check(FcitxKey_plus) || key.check(FcitxKey_KP_Add)) {
            input.TurnPage(true);
        } else if ((!key.hasModifier() && sym < 128 && std::ispunct(sym)) ||
                   key.check(FcitxKey_KP_Divide) || key.check(FcitxKey_KP_Multiply) || key.check(FcitxKey_KP_Decimal)) {
            event.filterAndAccept();
            return;
        } else {
            if (input.HasFullCodeCandidate()) input.FinishFullCode(Submit(ic));
            else input.Cancel();
            Render(ic, factory_);
            return;
        }
        event.filterAndAccept();
        Render(ic, factory_);
    }
};

class ZijingFactory : public AddonFactory {
    AddonInstance* create(AddonManager* manager) override {
        return new Zijing(manager->instance()->inputContextManager());
    }
};
}

#ifdef FCITX_ADDON_FACTORY_V2
FCITX_ADDON_FACTORY_V2(zijing, ZijingFactory)
#else
FCITX_ADDON_FACTORY(ZijingFactory)
#endif
