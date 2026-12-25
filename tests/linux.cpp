#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace fcitx;

struct Context : InputContext {
    std::string output;
    explicit Context(InputContextManager& manager) : InputContext(manager) { created(); }
    ~Context() override { destroy(); }
    const char* frontend() const override { return "zijing-test"; }
    void commitStringImpl(const std::string& text) override { output += text; }
    void deleteSurroundingTextImpl(int, unsigned int) override {}
    void forwardKeyImpl(const ForwardKeyEvent&) override {}
    void updatePreeditImpl() override {}
};

int main(int argc, char** argv) {
    const auto* data = std::getenv("XDG_DATA_HOME");
    if (!data || !*data || !std::filesystem::create_directory(data)) return 1;
    const auto table = std::filesystem::path(data) / "zijing/default.tsv";
    Instance instance(argc, argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    instance.initialize();
    auto* entry = instance.inputMethodManager().entry("zijing");
    auto* engine = dynamic_cast<InputMethodEngine*>(instance.addonManager().addon("zijing", true));
    assert(entry && engine);
    auto group = instance.inputMethodManager().currentGroup();
    group.inputMethodList().emplace_back("zijing");
    group.setDefaultInputMethod("zijing");
    instance.inputMethodManager().setGroup(group);
    Context ic(instance.inputContextManager());
    ic.focusIn();
    instance.setCurrentInputMethod(&ic, "zijing", true);
    assert(instance.inputMethod(&ic) == "zijing");
    auto press = [&](KeySym sym, KeyStates states = KeyStates()) {
        KeyEvent event(&ic, Key(sym, states));
        ic.keyEvent(event);
        return event.accepted();
    };
    auto type = [&](std::string letters) {
        for (char c : letters) assert(press(static_cast<KeySym>(c)));
    };
    auto& panel = ic.inputPanel();
    assert(!press(FcitxKey_a));
    std::filesystem::create_directories(table.parent_path());
    const auto source = table.parent_path() / "git.tsv";
    std::filesystem::create_symlink(source, table);
    std::ofstream(source) << "甲\tabcd\n乙\tabcd\n丙\tabcd\n丁\tabcd\nbad row\n";
    assert(!press(FcitxKey_A, KeyState::Shift));
    type("abc");
    assert(press(FcitxKey_BackSpace) && panel.auxUp().toString() == "ab");
    type("cd");
    assert(panel.clientPreedit().empty() && panel.candidateList()->size() == 3);
    assert(press(FcitxKey_plus, KeyState::Shift));
    assert(press(FcitxKey_exclam, KeyState::Shift));
    assert(press(FcitxKey_KP_Divide));
    assert(panel.auxUp().toString() == "abcd  2/2");
    assert(press(FcitxKey_minus) && press(FcitxKey_equal));
    assert(press(FcitxKey_1) && ic.output == "丁");
    type("abcd");
    std::ofstream(source.string() + ".new") << "𠀀\tabcd\n好\ta\n";
    std::filesystem::rename(source.string() + ".new", source);
    type("abcd");
    assert(ic.output == "丁甲𠀀" && panel.empty());
    std::filesystem::remove(source);
    type("a");
    panel.candidateList()->candidate(0).select(&ic);
    assert(ic.output == "丁甲𠀀好" && panel.empty());
    type("zzzz");
    assert(press(FcitxKey_Return) && ic.output == "丁甲𠀀好zzzz");
    assert(!press(FcitxKey_Return));
    type("a");
    assert(press(FcitxKey_Escape) && !press(FcitxKey_Escape));
    assert(!press(FcitxKey_w, KeyState::Ctrl));
    type("a");
    Context other(instance.inputContextManager());
    KeyEvent escape(&other, Key(FcitxKey_Escape));
    engine->keyEvent(*entry, escape);
    assert(!escape.accepted() && !panel.empty());
    ic.focusOut();
    assert(panel.empty());
    ic.focusIn();
    assert(!press(FcitxKey_space));
    type("a");
    InputContextEvent reset(&ic, EventType::InputContextReset);
    engine->deactivate(*entry, reset);
    assert(panel.empty() && !press(FcitxKey_space));
    ic.output.clear();
    assert(!press(FcitxKey_grave) && !press(FcitxKey_apostrophe));
    type("a`");
    assert(panel.auxUp().toString() == "a");
    assert(press(FcitxKey_Escape));
    std::ofstream(table.parent_path() / "search.tsv")
        << "一\tzx\tvi\tzux\n二\tzu\tvi\t\n操\tfm\tcc\tfkkkm\n跖\tzu\tvi\tzu\n𠮷\tzu\tji vi\tzu\n";
    type("zu`");
    assert(panel.auxUp().toString() == "形  zu  1/2");
    assert(press(FcitxKey_Page_Down) && press(FcitxKey_space));
    assert(ic.output == "一" && panel.empty());
    type("vi`'zu");
    assert(panel.auxUp().toString() == "音形  vi'zu  1/2");
    assert(press(FcitxKey_Return) && ic.output == "一");
    assert(press(FcitxKey_1) && ic.output == "一跖" && panel.empty());
    type("fk`kkm");
    assert(panel.auxUp().toString() == "形  fkkkm" && ic.output == "一跖");
    panel.candidateList()->candidate(0).select(&ic);
    assert(ic.output == "一跖操" && panel.empty());
    type("ji`'");
    assert(press(FcitxKey_space) && ic.output == "一跖操𠮷");
    type("z`");
    assert(press(FcitxKey_BackSpace) && panel.empty());
    type("zu`");
    assert(press(FcitxKey_Escape) && panel.empty());
    type("zu`");
    ic.focusOut();
    assert(panel.empty() && ic.output == "一跖操𠮷");
    ic.focusIn();
    type("a");
    assert(press(FcitxKey_space) && ic.output == "一跖操𠮷好");
    ic.setCapabilityFlags(CapabilityFlag::Password);
    assert(!press(FcitxKey_a));
}
